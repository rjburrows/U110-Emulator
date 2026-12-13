#include <juce_audio_utils/juce_audio_utils.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreMIDI/CoreMIDI.h>
#include "sysex.h"
#include <array>
#include "rom_catalog.h"
#include "hash.h"
#include "../tools/part_editing_audit.h"
#include <iostream>
#include <stdexcept>
#include <thread>
#include <chrono>
#include <dlfcn.h>
#include <execinfo.h>
#include <cstdlib>
#include <pthread.h>
namespace {
void check(bool ok,const char* why) {if (!ok) throw std::runtime_error(why);}
bool nativePilot=false;
// Optional Darwin allocator diagnostics, scoped to the thread invoking the
// wrapper. Count allocation events even when freed within the same callback.
class RenderMetrics {
public:
    explicit RenderMetrics(bool enabled) {
        if(!enabled) return;
        traceAllocations=std::getenv("U110_TRACE_ALLOCATIONS")!=nullptr;
        slot=static_cast<Logger*>(dlsym(RTLD_DEFAULT,"malloc_logger"));
        if(slot && !*slot && pthread_key_create(&counterKey,nullptr)==0) {
            *slot=countAllocation;
            ownsLogger=true;
        }
    }
    ~RenderMetrics() {
        if(ownsLogger) {
            *slot=nullptr;
            pthread_key_delete(counterKey);
        }
    }
    template<class Callback> void measure(bool resumed,Callback callback) {
        auto& stats=resumed?resume:active;
        const auto start=Clock::now();
        if(ownsLogger) pthread_setspecific(counterKey,&stats);
        callback();
        if(ownsLogger) pthread_setspecific(counterKey,nullptr);
        const auto duration=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
        stats.maxMicroseconds=std::max(duration,stats.maxMicroseconds);
        ++stats.blocks;
    }
    void print(const char* format) const {
        printStats(format,"active SysEx",active);
        printStats(format,"first resumed block",resume);
    }
private:
    using Clock=std::chrono::steady_clock;
    using Logger=void(*)(std::uint32_t,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uint32_t);
    struct AllocationStack { std::array<void*,16> frames{}; int depth=0; unsigned count=0; };
    struct Stats {
        unsigned blocks=0,allocations=0;
        double maxMicroseconds=0;
        std::array<AllocationStack,16> stacks{};
    };
    static inline bool traceAllocations=false;
    static inline pthread_key_t counterKey{};
    static void countAllocation(std::uint32_t type,std::uintptr_t,std::uintptr_t,std::uintptr_t,
                                std::uintptr_t result,std::uint32_t) {
        constexpr unsigned allocation=2;
        if(!result || !(type&allocation)) return;
        auto* stats=static_cast<Stats*>(pthread_getspecific(counterKey));
        if(!stats) return;
        ++stats->allocations;
        if(!traceAllocations) return;
        pthread_setspecific(counterKey,nullptr);
        AllocationStack sample;
        sample.depth=backtrace(sample.frames.data(),int(sample.frames.size()));
        pthread_setspecific(counterKey,stats);
        for(auto& stack:stats->stacks) {
            if(!stack.count) stack=sample;
            if(stack.depth!=sample.depth || stack.frames!=sample.frames) continue;
            ++stack.count;
            break;
        }
    }
    void printStats(const char* format,const char* test,const Stats& stats) const {
        std::cout<<format<<" "<<test<<": "<<stats.blocks<<" blocks, max "
                 <<stats.maxMicroseconds<<" us, ";
        if(ownsLogger) std::cout<<stats.allocations<<" allocation events";
        else std::cout<<"allocation instrumentation unavailable";
        std::cout<<"\n";
        for(const auto& stack:stats.stacks) {
            if(!stack.count) break;
            std::cout<<"  "<<stack.count<<" events at\n";
            for(int i=2;i<stack.depth;++i) {
                Dl_info info{};
                if(dladdr(stack.frames[std::size_t(i)],&info) && info.dli_fbase)
                    std::cout<<"    "<<(info.dli_sname?info.dli_sname:"(local)")
                             <<" "<<info.dli_fname<<" + 0x"<<std::hex
                             <<(reinterpret_cast<std::uintptr_t>(stack.frames[std::size_t(i)])-
                                 reinterpret_cast<std::uintptr_t>(info.dli_fbase))<<std::dec<<"\n";
            }
        }
    }
    Logger* slot=nullptr;
    bool ownsLogger=false;
    Stats active,resume;
};

std::array<std::uint8_t,13> requestTemporary(unsigned device) {
    // Address 01 01 00, size 00 02 00, checksum 7c.
    return {0xf0,0x41,std::uint8_t(device),0x23,0x11,1,1,0,0,2,0,0x7c,0xf7};
}
bool isTemporaryReply(const u110::Bytes& bytes) {
    if(std::count(bytes.begin(),bytes.end(),0xf7)!=2) return false;
    const auto data=u110::parsePatchFile(bytes);
    return data.temporary && data.patches==1 && data.packets.size()==2;
}
OSStatus captureAuMidi(void* context,const AudioTimeStamp*,UInt32,const MIDIPacketList* packets) {
    auto& bytes=*static_cast<u110::Bytes*>(context);
    const auto* packet=&packets->packet[0];
    for(unsigned n=0;n<packets->numPackets;++n) {
        bytes.insert(bytes.end(),packet->data,packet->data+packet->length);
        packet=MIDIPacketNext(packet);
    }
    return noErr;
}
#include "multi_output_bundle.h"
void vst3(const juce::String& path,const juce::String& romFolder) {
    juce::VST3PluginFormat format;juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile(types,path);check(types.size()==1,"VST3 discovery failed");
    check(types[0]->name=="U-110 Emulator" && types[0]->isInstrument,"VST3 identity/instrument type");
    check(types[0]->manufacturerName=="MIDI Vintage","VST3 manufacturer display name");
    juce::String error;auto plugin=format.createInstanceFromDescription(*types[0],48000,128,error);
    check(bool(plugin),error.toRawUTF8());check(plugin->getBusCount(false)==7,"VST3 exposes Mix and six independent buses");auto mixOnly=plugin->getBusesLayout();for(int bus=1;bus<7;++bus)mixOnly.outputBuses.set(bus,juce::AudioChannelSet::disabled());check(plugin->setBusesLayout(mixOnly),"VST3 supports the existing Mix-only arrangement");plugin->prepareToPlay(48000,128);
    juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
    midi.ensureSize(128 * (266 + 6) + 4096 * 4 + (266 + 6));
    audio.applyGain(0);
    for(int ch=0;ch<2;++ch) for(int n=0;n<128;++n) audio.setSample(ch,n,1);
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);plugin->processBlock(audio,midi);
    check(audio.getMagnitude(0,128)==0 && midi.isEmpty(),"VST3 callback output");
    juce::MemoryBlock state;plugin->getStateInformation(state);check(state.getSize()>0,"VST3 state save");
    plugin->setStateInformation(state.getData(),int(state.getSize()));
    {std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());check(bool(editor),"VST3 editor creation");}
    if(romFolder.isNotEmpty()) {
        juce::XmlElement xml("U110LoaderState");xml.setAttribute("schema",nativePilot?"3":"2");xml.setAttribute("romFolder",romFolder);xml.setAttribute("volume",0.75);if(nativePilot)xml.setAttribute("engine","native");
        juce::MemoryBlock settings;juce::AudioProcessor::copyXmlToBinary(xml,settings);
        // The host instance serializes an outer VST3 container, not the raw
        // AudioProcessor XML. Replace its IComponent chunk through that format.
        auto container=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));check(bool(container),"VST3 state container");
        container->deleteAllChildElementsWithTagName("IComponent");container->createNewChildElement("IComponent")->addTextElement(settings.toBase64Encoding());
        juce::MemoryBlock wrapped;juce::AudioProcessor::copyXmlToBinary(*container,wrapped);plugin->setStateInformation(wrapped.getData(),int(wrapped.getSize()));
        bool heard=false;
        for(unsigned i=0;i<12000 && !heard;++i) {
            midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);plugin->processBlock(audio,midi);
            heard=audio.getMagnitude(0,128)>0.001f;
            if(!heard)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(heard,"Actual VST3 must render ROM audio after asynchronous load");
        midi.addEvent(juce::MidiMessage::allNotesOff(1),0);
        for(unsigned i=0;i<500;++i)plugin->processBlock(audio,midi);
        check(audio.getMagnitude(0,128)==0,"Actual VST3 note-off must become silent");
        std::cout<<"PASS: actual VST3 external ROM load, native U-110 audio and completed note-off\n";
        if(nativePilot) {
            midi.addEvent(juce::MidiMessage::programChange(16,59),0);for(unsigned i=0;i<100;++i)plugin->processBlock(audio,midi);
            for(int ch:{10,2,1,3,4,5})midi.addEvent(juce::MidiMessage::noteOn(ch,ch==10?36:60,juce::uint8(100)),0);
            float multiPeak=0;for(unsigned i=0;i<200;++i){plugin->processBlock(audio,midi);multiPeak=std::max(multiPeak,audio.getMagnitude(0,128));}
            check(multiPeak>.01f,"Actual VST3 factory multi plays across channel routing");
            midi.addEvent(juce::MidiMessage::controllerEvent(1,7,0),0);for(unsigned i=0;i<100;++i)plugin->processBlock(audio,midi);
            check(audio.getMagnitude(0,128)>.001f,"VST3 channel-1 CC7 does not mute other parts");
            for(int ch:{10,2,1,3,4,5})midi.addEvent(juce::MidiMessage::allNotesOff(ch),0);
            for(unsigned i=0;i<1200;++i)plugin->processBlock(audio,midi);
            check(audio.getMagnitude(0,128)==0,"Actual VST3 six-part all-notes-off completes");
            u110::Bytes sysexReply;
            RenderMetrics metrics(true);
            unsigned device=0;
            for(;device<16 && sysexReply.empty();++device) {
                const auto rq=requestTemporary(device);
                midi.addEvent(rq.data(),int(rq.size()),0);
                for(unsigned i=0;i<240;++i) {
                    metrics.measure(false,[&]{plugin->processBlock(audio,midi);});
                    for(const auto event:midi)
                        sysexReply.insert(sysexReply.end(),event.data,event.data+event.numBytes);
                    midi.clear();
                }
            }
            check(isTemporaryReply(sysexReply),"VST3 host MIDI transports native RQ1/DT1");
            const std::array<std::uint8_t,13> bankRequest{
                0xf0,0x41,std::uint8_t(device-1),0x23,0x11,2,0,0,1,0,0,0x7d,0xf7};
            u110::Bytes previousBank;
            for(unsigned repeat=0;repeat<2;++repeat) {
                u110::Bytes bank;
                unsigned frames=0;
                midi.addEvent(bankRequest.data(),int(bankRequest.size()),0);
                for(unsigned block=0;block<4096 && frames<128;++block) {
                    metrics.measure(false,[&]{plugin->processBlock(audio,midi);});
                    for(const auto event:midi) {
                        bank.insert(bank.end(),event.data,event.data+event.numBytes);
                        ++frames;
                    }
                    midi.clear();
                }
                const auto parsed=u110::parsePatchFile(bank);
                check(frames==128 && parsed.patches==64 && !parsed.temporary,
                      "VST3 host MIDI delivers a complete checked factory bank");
                check(previousBank.empty() || previousBank==bank,"Repeated VST3 bank replies match byte for byte");
                previousBank=std::move(bank);
            }
            for(unsigned i=0;i<3;++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(350));
                metrics.measure(true,[&]{plugin->processBlock(audio,midi);});
                midi.clear();
            }
            metrics.print("VST3");
            std::cout<<"PASS: actual VST3 native multi, isolated channel volume and six-part release\n";
        }
    }
    if(nativePilot && romFolder.isNotEmpty())vstOutputs(*plugin,romFolder);
    plugin->releaseResources();std::cout << "PASS: real VST3 discovery, identity, instantiate, callback, state and editor\n";
}
void au(const juce::String& path,const juce::String& romFolder) {
    auto url=CFURLCreateFromFileSystemRepresentation(nullptr,reinterpret_cast<const UInt8*>(path.toRawUTF8()),path.getNumBytesAsUTF8(),true);
    check(url!=nullptr,"AU URL");auto bundle=CFBundleCreate(nullptr,url);CFRelease(url);check(bundle!=nullptr,"AU bundle");
    check(CFBundleLoadExecutable(bundle),"AU executable load");
    auto entries=static_cast<CFArrayRef>(CFBundleGetValueForInfoDictionaryKey(bundle,CFSTR("AudioComponents")));
    check(entries && CFArrayGetCount(entries)==1,"AU component metadata");
    auto entry=static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(entries,0));
    auto symbol=static_cast<CFStringRef>(CFDictionaryGetValue(entry,CFSTR("factoryFunction")));
    check(symbol!=nullptr,"AU factory name");
    auto factory=reinterpret_cast<AudioComponentFactoryFunction>(CFBundleGetFunctionPointerForName(bundle,symbol));
    check(factory!=nullptr,"AU factory entry point");
    AudioComponentDescription desc{};desc.componentType=kAudioUnitType_MusicDevice;desc.componentSubType='Uone';desc.componentManufacturer='Rmid';desc.componentFlags=kAudioComponentFlag_SandboxSafe;
    auto* api=static_cast<AudioComponentPlugInInterface*>(factory(&desc));
    check(api && api->Open && api->Close && api->Lookup,"AU factory interface");
    // Direct ABI smoke check: no persistent install or AudioComponent registrar.
    // A null host instance means system registration/discovery is not exercised.
    check(api->Open(api,nullptr)==noErr,"AU factory Open");
    auto setProperty=reinterpret_cast<AudioUnitSetPropertyProc>(api->Lookup(kAudioUnitSetPropertySelect));
    auto initialize=reinterpret_cast<AudioUnitInitializeProc>(api->Lookup(kAudioUnitInitializeSelect));
    auto uninitialize=reinterpret_cast<AudioUnitUninitializeProc>(api->Lookup(kAudioUnitUninitializeSelect));
    auto render=reinterpret_cast<AudioUnitRenderProc>(api->Lookup(kAudioUnitRenderSelect));
    check(setProperty && initialize && uninitialize && render,"AU method selectors");
    const auto busProperty=reinterpret_cast<AudioUnitGetPropertyProc>(api->Lookup(kAudioUnitGetPropertySelect));UInt32 outputElements=0,elementBytes=sizeof(outputElements);check(busProperty && busProperty(api,kAudioUnitProperty_ElementCount,kAudioUnitScope_Output,0,&outputElements,&elementBytes)==noErr && outputElements==7,"AU exposes Mix plus six mono output elements");
    AudioStreamBasicDescription stream{};stream.mSampleRate=48000;stream.mFormatID=kAudioFormatLinearPCM;
    stream.mFormatFlags=kAudioFormatFlagsNativeFloatPacked|kAudioFormatFlagIsNonInterleaved;
    stream.mBytesPerPacket=4;stream.mFramesPerPacket=1;stream.mBytesPerFrame=4;stream.mChannelsPerFrame=2;stream.mBitsPerChannel=32;
    check(setProperty(api,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&stream,sizeof(stream))==noErr,"AU output format");
    check(initialize(api)==noErr,"AU initialization");
    std::array<float,128> left,right;left.fill(1);right.fill(1);
    struct Buffers {UInt32 count;AudioBuffer buffers[2];} buffers{2,{{1,sizeof(left),left.data()},{1,sizeof(right),right.data()}}};
    AudioTimeStamp time{};time.mFlags=kAudioTimeStampSampleTimeValid;AudioUnitRenderActionFlags flags=0;
    check(render(api,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&buffers))==noErr,"AU render");
    for (auto v:left) check(v==0,"AU left silence");for (auto v:right) check(v==0,"AU right silence");
    if(romFolder.isNotEmpty()) {
        auto* unit=api;
        const auto getProperty=reinterpret_cast<AudioUnitGetPropertyProc>(api->Lookup(kAudioUnitGetPropertySelect));
        const auto sendMidi=reinterpret_cast<MusicDeviceMIDIEventProc>(api->Lookup(kMusicDeviceMIDIEventSelect));
        check(getProperty && sendMidi,"AU state/MIDI method selectors");
        CFPropertyListRef saved=nullptr;UInt32 bytes=sizeof(saved);
        check(getProperty(unit,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&saved,&bytes)==noErr,"AU state dictionary");
        auto state=CFDictionaryCreateMutableCopy(nullptr,0,static_cast<CFDictionaryRef>(saved));CFRelease(saved);
        juce::XmlElement xml("U110LoaderState");xml.setAttribute("schema",nativePilot?"3":"2");xml.setAttribute("romFolder",romFolder);xml.setAttribute("volume",0.75);if(nativePilot)xml.setAttribute("engine","native");
        juce::MemoryBlock payload;juce::AudioProcessor::copyXmlToBinary(xml,payload);
        auto data=CFDataCreate(nullptr,static_cast<const UInt8*>(payload.getData()),CFIndex(payload.getSize()));
        CFDictionarySetValue(state,CFSTR("jucePluginState"),data);CFRelease(data);CFPropertyListRef property=state;
        check(setProperty(unit,kAudioUnitProperty_ClassInfo,kAudioUnitScope_Global,0,&property,sizeof(property))==noErr,"AU external ROM folder state");CFRelease(state);
        bool heard=false;time.mSampleTime=0;
        for(unsigned i=0;i<12000 && !heard;++i) {
            check(sendMidi(unit,0x90,60,100,0)==noErr,"AU MIDI note-on");flags=0;time.mSampleTime+=128;
            check(render(unit,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&buffers))==noErr,"AU private audio render");
            for(float value:left)heard=heard || std::abs(value)>0.001f;
            if(!heard)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(heard,"Actual AU must render audible ROM piano");sendMidi(unit,0xb0,123,0,0);
        for(unsigned i=0;i<500;++i){time.mSampleTime+=128;flags=0;check(render(unit,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&buffers))==noErr,"AU release render");}
        for(float value:left)check(value==0,"Actual AU completed note-off");
        std::cout<<"PASS: actual AU direct factory ABI, external ROM load, native U-110 audio and completed note-off\n";
        if(nativePilot) {
            const auto blocks=[&](unsigned count){float peak=0;for(unsigned i=0;i<count;++i){time.mSampleTime+=128;flags=0;check(render(unit,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&buffers))==noErr,"AU multi render");for(float value:left)peak=std::max(peak,std::abs(value));}return peak;};
            check(sendMidi(unit,0xcf,59,0,0)==noErr,"AU global program change");blocks(100);
            for(unsigned ch:{10,2,1,3,4,5})check(sendMidi(unit,0x90|(ch-1),ch==10?36:60,100,0)==noErr,"AU part note-on");
            check(blocks(200)>.01f,"Actual AU factory multi plays across channel routing");
            check(sendMidi(unit,0xb0,7,0,0)==noErr,"AU part volume");blocks(100);float last=0;for(float value:left)last=std::max(last,std::abs(value));
            check(last>.001f,"AU channel-1 CC7 does not mute other parts");
            for(unsigned ch:{10,2,1,3,4,5})check(sendMidi(unit,0xb0|(ch-1),123,0,0)==noErr,"AU part all notes off");blocks(1200);
            for(float value:left)check(value==0,"Actual AU six-part all-notes-off completes");
            const auto sendSysex=reinterpret_cast<MusicDeviceSysExProc>(api->Lookup(kMusicDeviceSysExSelect));
            u110::Bytes sysexReply;
            sysexReply.reserve(512);
            const AUMIDIOutputCallbackStruct callback{captureAuMidi,&sysexReply};
            check(sendSysex && setProperty(unit,kAudioUnitProperty_MIDIOutputCallback,kAudioUnitScope_Global,0,
                                           &callback,sizeof(callback))==noErr,"AU native SysEx selectors and MIDI output callback");
            RenderMetrics metrics(true);
            const auto timedRender=[&](bool resumed) {
                time.mSampleTime+=128;
                flags=0;
                OSStatus result=noErr;
                metrics.measure(resumed,[&]{result=render(unit,&flags,&time,0,128,reinterpret_cast<AudioBufferList*>(&buffers));});
                check(result==noErr,"Timed AU render");
            };
            for(unsigned device=0;device<16 && sysexReply.empty();++device) {
                const auto rq=requestTemporary(device);
                check(sendSysex(unit,rq.data(),UInt32(rq.size()))==noErr,"AU host SysEx input");
                for(unsigned i=0;i<240;++i) timedRender(false);
            }
            check(isTemporaryReply(sysexReply),"AU host MIDI transports native RQ1/DT1");
            for(unsigned i=0;i<3;++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(350));
                timedRender(true);
            }
            metrics.print("AU");
            const AUMIDIOutputCallbackStruct clearCallback{};
            check(setProperty(unit,kAudioUnitProperty_MIDIOutputCallback,kAudioUnitScope_Global,0,
                              &clearCallback,sizeof(clearCallback))==noErr,"Clear AU MIDI callback");
            std::cout<<"PASS: actual AU native multi, isolated channel volume and six-part release\n";
        }
    }

    if(nativePilot && romFolder.isNotEmpty())auOutputs(api,romFolder,time);
    check(uninitialize(api)==noErr,"AU uninitializes before changing output format");
    for(unsigned bus=1;bus<outputElements;++bus)
        check(setProperty(api,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,bus,&stream,sizeof(stream))==noErr,
              "Logic-style AU stereo auxiliary format");
    check(initialize(api)==noErr,"Logic-style AU with seven stereo pairs initializes");
    AudioUnitCocoaViewInfo cocoa{};
    UInt32 cocoaBytes=sizeof(cocoa);
    check(busProperty(api,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,&cocoa,&cocoaBytes)==noErr &&
          cocoa.mCocoaAUViewBundleLocation && cocoa.mCocoaAUViewClass[0],"Multi-output AU advertises its custom Cocoa editor");
    CFRelease(cocoa.mCocoaAUViewBundleLocation);
    CFRelease(cocoa.mCocoaAUViewClass[0]);
    if(nativePilot && romFolder.isNotEmpty())auOutputs(api,romFolder,time,2);
    else {
        for(unsigned bus=0;bus<outputElements;++bus) {
            left.fill(1);right.fill(1);
            flags=0;
            check(render(api,&flags,&time,bus,128,reinterpret_cast<AudioBufferList*>(&buffers))==noErr,
                  "Logic-style AU renders both channels on every bus");
            check(std::all_of(left.begin(),left.end(),[](float sample){return sample==0;}) &&
                  std::all_of(right.begin(),right.end(),[](float sample){return sample==0;}),
                  "Logic-style AU clears both channels of every unloaded bus");
        }
    }
    check(uninitialize(api)==noErr,"Multi-output AU uninitializes");
    api->Close(api);
    // Keep the executable mapped for any framework teardown work.
    CFRelease(bundle);std::cout << "PASS: real AU direct factory ABI: Open, selectors, initialization and render (system registration untested)\n";
}
}
int main(int argc,char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    try {if(argc==4 && std::string(argv[1])=="--au-only") {au(juce::String::fromUTF8(argv[2]),juce::String::fromUTF8(argv[3]));return 0;}check(argc==3 || argc==4 || (argc==5 && std::string(argv[4])=="--native"),"Usage: U110BundleTest VST3_BUNDLE AU_BUNDLE [ROM_FOLDER [--native]]");nativePilot=argc==5;if(nativePilot)std::cout<<"Testing native U-110 backend\n";vst3(juce::String::fromUTF8(argv[1]),argc>=4?juce::String::fromUTF8(argv[3]):juce::String{});au(juce::String::fromUTF8(argv[2]),argc>=4?juce::String::fromUTF8(argv[3]):juce::String{});}
    catch(const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
