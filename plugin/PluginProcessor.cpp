#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ProjectState.h"
#include "playback_limits.h"
#include <chrono>
#include <cmath>
#include <cstdio>
namespace {
using Clock=std::chrono::steady_clock;
std::int64_t millisecondsNow() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}
juce::File romConfigFile(const juce::String& manufacturer=JucePlugin_Manufacturer) {
    auto directory=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    directory=directory.getChildFile("Application Support");
#endif
    return directory.getChildFile(manufacturer).getChildFile("U-110 Emulator/rom-locations.xml");
}

std::function<bool()> prepareRomConfig(const juce::File& file,const std::string& folder,bool replace) {
    if(!replace && file.existsAsFile())return []{return true;};
    if(!file.getParentDirectory().createDirectory().wasOk())return {};
    juce::XmlElement xml("U110RomLocations");
    xml.setAttribute("version",1);
    xml.setAttribute("folder",juce::String::fromUTF8(folder.c_str()));
    auto pending=std::make_shared<juce::TemporaryFile>(file);
    if(!xml.writeTo(pending->getFile()))return {};
    return [file,pending,replace] {
        const std::filesystem::path staged(pending->getFile().getFullPathName().toStdString());
        const std::filesystem::path target(file.getFullPathName().toStdString());
        std::error_code error;
        if(replace) {
            std::filesystem::rename(staged,target,error);
            return !error;
        }
#if JUCE_MAC
        if(::renamex_np(staged.c_str(),target.c_str(),RENAME_EXCL)==0)return true;
#else
        std::filesystem::create_hard_link(staged,target,error);
        if(!error)return true;
#endif
        return file.existsAsFile();
    };
}

juce::File standaloneSettingsFile() {
    // This is the settings file owned by JUCE's default standalone wrapper.
    juce::PropertiesFile::Options options;
    options.applicationName=JucePlugin_Name;
    options.filenameSuffix=".settings";
    options.osxLibrarySubFolder="Application Support";
#if JUCE_LINUX || JUCE_BSD
    options.folderName="~/.config";
#endif
    return options.getDefaultFile();
}

constexpr int idleQuantumMs=2;
constexpr int hostIdleMs=250;

constexpr int idleTailMs=1500;
// Give a quiet host one short settling period. Panel, voice and wire
// activity still extend the full firmware service window.
constexpr int quietGraceMs=100;
constexpr int idleSliceFrames=16;
constexpr unsigned maxTxBytesPerBlock=4096;
// JUCE stores a 32-bit sample position and a 16-bit length for each event.
constexpr std::size_t midiHeaderBytes=sizeof(juce::int32)+sizeof(juce::uint16);
}
U110Processor::U110Processor(std::shared_ptr<MidiTransferBackend> backend,juce::File romConfig,
                             LoaderSession::WorkerHooks workerHooks):AudioProcessor(BusesProperties().withOutput("Mix",juce::AudioChannelSet::stereo(),true)
    .withOutput("Multi Out 1 (dry)",juce::AudioChannelSet::mono(),false)
    .withOutput("Multi Out 2 (dry)",juce::AudioChannelSet::mono(),false)
    .withOutput("Multi Out 3 (dry)",juce::AudioChannelSet::mono(),false)
    .withOutput("Multi Out 4 (dry)",juce::AudioChannelSet::mono(),false)
    .withOutput("Multi Out 5 (dry)",juce::AudioChannelSet::mono(),false)
    .withOutput("Multi Out 6 (dry)",juce::AudioChannelSet::mono(),false)),session(&idleWake,romConfig==juce::File{}?LoaderSession::PrepareRomFolderSave{}:
        [romConfig](const std::string& folder,bool replace){return prepareRomConfig(romConfig,folder,replace);},std::move(workerHooks)),
    nativeSysex(midiActivity,std::move(backend),&idleWake),
    lastHostBlock(millisecondsNow()),idleWorker([this]{idleLoop();}) {
    auto savedConfig=romConfig;
    // Existing installations can still read the old location. Config saves
    // future changes through the callback bound to the current location.
    if(romConfig==romConfigFile() && !romConfig.exists())
        savedConfig=romConfigFile("RolandMIDI");
    if(savedConfig==juce::File{} || !savedConfig.exists()) return;
    auto xml=savedConfig.existsAsFile() && savedConfig.getSize()<=32768?juce::XmlDocument::parse(savedConfig):nullptr;
    const auto path=xml && xml->hasTagName("U110RomLocations") && xml->getIntAttribute("version")==1
        ?xml->getStringAttribute("folder"):juce::String{};
    if(!juce::File::isAbsolutePath(path)) {
        session.reportError("Saved ROM folder is invalid. Choose a folder in Config.",LoaderFailure::RomLoad);
        return;
    }
    session.request(path.toStdString(),{},{},LoaderSession::RomLoad::Default);
}
U110Processor::~U110Processor() {
    stopIdle.store(true);
    idleWake.signal();
    idleWorker.join();
}
void U110Processor::clearTransport(std::uint64_t generation) {
    deferredBytes=0;
    auxiliaryLayout.store(0);
    audition.store(false);
    resetFirmwareGeneration(0);
    if(generation) resetFirmwareGeneration(generation);
    dryOutputsAvailable.store(false);
    lastHostBlock.store(millisecondsNow(),std::memory_order_release);
}
void U110Processor::resetFirmwareGeneration(std::uint64_t generation) {
    sysexGeneration=generation;
    nativeSysex.audioGeneration(generation);
    auditionRemaining=0;
    sysexRemaining=0;
    transferInProgress=false;
    hostFrameCount=0;
    idleHostMidi.clear();
}
void U110Processor::prepareToPlay(double rate,int maxBlockSize) {
    const juce::ScopedLock lock(nativeLock);
    sampleRate=rate;
    hostIdleThresholdMs=hostIdleMs;
    if(std::isfinite(rate) && rate>=8000 && rate<=384000) {
        const auto twoBlocksMs=std::int64_t(std::ceil(2000.*std::max(0,maxBlockSize)/rate));
        hostIdleThresholdMs=std::max<std::int64_t>(hostIdleMs,twoBlocksMs);
    }
    session.resetAudio();
    clearTransport();
    resetBeforeIdle=false;
    idleWake.signal();
}
void U110Processor::releaseResources() {
    const juce::ScopedLock lock(nativeLock);
    // Defer the reboot until prepare or the first idle operation that needs it.
    resetBeforeIdle=true;
    clearTransport(session.audioGeneration());
}
void U110Processor::idleLoop() {
    juce::AudioBuffer<float> scratch(2,idleSliceFrames);
    juce::MidiBuffer unused;
    std::int64_t serviceUntil=0,checkedHost=-1;
    while(!stopIdle.load(std::memory_order_relaxed)) {
        const auto started=Clock::now();
        const auto now=millisecondsNow();
        const auto lastHost=lastHostBlock.load(std::memory_order_acquire);
        const auto threshold=hostIdleThresholdMs.load(std::memory_order_relaxed);
        const auto elapsed=now-lastHost;
        const auto hasWork=[&]{
            return session.needsAudioService() || nativeSysex.hasPendingInput() ||
                audition.load(std::memory_order_relaxed);
        };
        if(elapsed>=threshold && hasWork())serviceUntil=now+idleTailMs;
        bool serviced=false,parked=false;
        // Always inspect at least one quantum after the last callback, even
        // if a delayed wake or a large host block exceeded the grace window.
        const bool needsQuantum=checkedHost!=lastHost || elapsed<threshold+quietGraceMs;
        if(elapsed>=threshold && (now<serviceUntil || needsQuantum)) {
            for(int remaining=0;;) {
                if(hostWaiting.load(std::memory_order_acquire))break;
                const juce::ScopedTryLock lock(nativeLock);
                if(!lock.isLocked() || hostWaiting.load(std::memory_order_acquire) ||
                   now-lastHostBlock.load(std::memory_order_acquire)<hostIdleThresholdMs.load() ||
                   !std::isfinite(sampleRate) || sampleRate<8000 || sampleRate>384000)break;
                if(resetBeforeIdle) {
                    if(!hasWork()) {
                        parked=true;
                        break;
                    }
                    session.requestIdleReset();
                    resetBeforeIdle=false;
                }
                if(session.idleResetInFlight())break;
                if(!serviced)remaining=juce::roundToInt(sampleRate*idleQuantumMs/1000.);
                const int frames=std::min(remaining,idleSliceFrames);
                scratch.setSize(2,frames,false,false,true);
                processNativeBlock(scratch,unused,RenderOwner::IdleWorker);
                if(!session.audioGeneration()) {
                    checkedHost=lastHost;
                    serviceUntil=0;
                    break;
                }
                if(transferInProgress || auditionRemaining || sysexRemaining ||
                   (frames==remaining && session.firmwareWorkPending()))
                    serviceUntil=now+idleTailMs;
                serviced=true;
                remaining-=frames;
                if(!remaining) {
                    checkedHost=lastHost;
                    break;
                }
            }
        }
        if(parked) idleWake.wait();
        else if(serviced) std::this_thread::sleep_until(started+std::chrono::milliseconds(idleQuantumMs));
        else if(elapsed<threshold) idleWake.wait(int(threshold-elapsed));
        else if(hasWork() || now<serviceUntil || checkedHost!=lastHost || elapsed<threshold+quietGraceMs) idleWake.wait(15);
        else idleWake.wait();
    }
}
bool U110Processor::isBusesLayoutSupported(const BusesLayout& buses) const {
    if(!buses.inputBuses.isEmpty() || buses.outputBuses.size()!=7 || buses.getMainOutputChannelSet()!=juce::AudioChannelSet::stereo())return false;
    const bool stereoAux=wrapperType==wrapperType_AudioUnit;
    for(int i=1;i<7;++i) {
        const auto& output=buses.outputBuses[i];
        if(output.isDisabled() || output==juce::AudioChannelSet::mono())continue;
        if(!stereoAux || output!=juce::AudioChannelSet::stereo())return false;
    }
    return true;
}
void U110Processor::deferHostInput(const juce::MidiBuffer& midi) noexcept {
    ++deferredBlocks;
    for(const auto event:midi) {
        if(event.numBytes<=0) continue;
        const auto size=std::size_t(event.numBytes);
        if(size>u110::maxSysExPacketBytes || deferredBytes+size+2>deferredMidi.size()) {
            // Never replay a partial transfer or leave a lost note-off hanging.
            ++deferredOverflows;
            deferredBytes=0;
            session.requestPanic();
            return;
        }
        deferredMidi[deferredBytes++]=juce::uint8(size);
        deferredMidi[deferredBytes++]=juce::uint8(size>>8);
        std::memcpy(deferredMidi.data()+deferredBytes,event.data,size);
        deferredBytes+=size;
    }
}

void U110Processor::dispatchInput(const juce::uint8* bytes,int size) {
    if(size>0 && bytes[0]==0xf0) nativeSysex.hostInput(bytes,unsigned(size));
    else session.midiAudio(bytes,std::size_t(size));
}

void U110Processor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    hostWaiting.store(true,std::memory_order_release);
    const auto now=millisecondsNow();
    if(now-lastHostBlock.exchange(now)>=hostIdleMs) idleWake.signal();
    const juce::ScopedTryLock lock(nativeLock);
    hostWaiting.store(false,std::memory_order_release);
    if(!lock.isLocked()) {
        deferHostInput(midi);
        midi.clear();
        audio.clear();
        return;
    }
    // A returning host can carry new note events in this block. Let those
    // events stay on the active engine if the idle reset is still building.
    if(session.idleResetInFlight())session.cancelIdleReset();
    processNativeBlock(audio,midi,RenderOwner::Host);
    lastHostBlock.store(millisecondsNow(),std::memory_order_release);
}
std::array<float*,6> U110Processor::dryBusPointers(juce::AudioBuffer<float>& audio,
                                                   std::array<float*,6>& stereoRight) const {
    std::array<float*,6> pointers{};
    for(int bus=1;bus<=int(pointers.size());++bus) {
        const auto channels=getChannelCountOfBus(false,bus);
        if(channels==0)continue;
        const auto index=std::size_t(bus-1);
        const int channel=getChannelIndexInProcessBlockBuffer(false,bus,0);
        if(channel<2 || channel>=audio.getNumChannels())continue;
        pointers[index]=audio.getWritePointer(channel);
        if(channels==2 && channel+1<audio.getNumChannels())
            stereoRight[index]=audio.getWritePointer(channel+1);
    }
    return pointers;
}
void U110Processor::processNativeBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi,RenderOwner owner) {
    const bool hostCallback=owner==RenderOwner::Host;
    juce::ScopedNoDenormals noDenormals;
    session.beginAudioBlock(&masterGain);
    const auto generation=session.audioGeneration();
    if(sysexGeneration!=generation) resetFirmwareGeneration(generation);
    if(!hostCallback && !generation) { audio.clear(); return; }
    if(audio.getNumChannels()<2) {
        audio.clear();
        dryOutputsAvailable.store(false);
        for(const auto item:midi) midiActivity.observe(item.data,std::size_t(item.numBytes));
        midi.clear();
        return;
    }
    if(hostCallback) {
        for(int c=getTotalNumOutputChannels();c<audio.getNumChannels();++c)
            audio.clear(c,0,audio.getNumSamples());
    }
    if(audition.exchange(false) && session.auditionAudio(true)) {
        midiActivity.flashGlobal();
        auditionRemaining=int(sampleRate*0.5);
    }
    std::array<float*,6> stereoRight{};
    const auto dry=hostCallback ? dryBusPointers(audio,stereoRight) : std::array<float*,6>{};
    const bool hasDryOutputs=std::any_of(dry.begin(),dry.end(),[](const auto* channel){return channel!=nullptr;});
    if(hostCallback) {
        unsigned layout=0;
        for(std::size_t i=0;i<dry.size();++i)
            if(dry[i]) layout+=stereoRight[i]?256u:1u;
        auxiliaryLayout.store(layout,std::memory_order_relaxed);
        for(std::size_t pos=0;pos<deferredBytes;) {
            const int size=deferredMidi[pos]+256*deferredMidi[pos+1];
            pos+=2;
            midiActivity.observe(deferredMidi.data()+pos,std::size_t(size));
            dispatchInput(deferredMidi.data()+pos,size);
            pos+=std::size_t(size);
        }
        deferredBytes=0;
    }
    bool allDryValid=hasDryOutputs && audio.getNumSamples()>0;
    int rendered=0;
    const auto renderTo=[&](int end) {
        while(end>rendered) {
            startPendingSysEx();
            int count=auditionRemaining>0?std::min(end-rendered,auditionRemaining):end-rendered;
            if(sysexRemaining>0)count=std::min(count,sysexRemaining);
            std::array<float*,6> segmentDry{};
            if(hasDryOutputs)
                for(unsigned c=0;c<dry.size();++c) segmentDry[c]=dry[c]?dry[c]+rendered:nullptr;
            bool valid=false;
            session.renderAudio(audio.getWritePointer(0)+rendered,audio.getWritePointer(1)+rendered,
                std::size_t(count),sampleRate,masterGain.load(std::memory_order_relaxed),hasDryOutputs?segmentDry.data():nullptr,hasDryOutputs?&valid:nullptr);
            allDryValid&=valid;
            rendered+=count;
            advanceAudioTimers(count);
        }
    };
    for(const auto item:midi) {
        midiActivity.observe(item.data,std::size_t(item.numBytes));
        const int position=juce::jlimit(rendered,audio.getNumSamples(),item.samplePosition);
        renderTo(position);
        dispatchInput(item.data,item.numBytes);
    }
    renderTo(audio.getNumSamples());midi.clear();
    if(hostCallback) {
        for(std::size_t bus=0;bus<stereoRight.size();++bus)
            if(stereoRight[bus])
                juce::FloatVectorOperations::copy(stereoRight[bus],dry[bus],audio.getNumSamples());
        dryOutputsAvailable.store(allDryValid,std::memory_order_relaxed);
    }
    session.publishNativeState();
    drainFirmwareMidi(hostCallback ? &midi : nullptr,audio.getNumSamples()-1);
}
void U110Processor::startPendingSysEx() {
    if(sysexRemaining>0)return;
    NativeSysexPorts::Packet packet;
    if(!nativeSysex.popInput(packet))return;
    if(!session.sysexAudio(packet.bytes.data(),packet.size))nativeSysex.inputRejected();
    else if(packet.fromFile)midiActivity.flashGlobal();
    const auto micros=double(packet.size)*320.+((packet.fromFile || nativeSysex.safePacing())?u110::safeSysExGapMicroseconds:0.);
    sysexRemaining=std::max(1,int(std::ceil(micros*sampleRate/1000000.)));
}
void U110Processor::advanceAudioTimers(int frames) {
    sysexRemaining=std::max(0,sysexRemaining-frames);
    if(auditionRemaining<=0)return;
    auditionRemaining-=frames;
    if(!auditionRemaining && session.auditionAudio(false))midiActivity.flashGlobal();
}
void U110Processor::drainFirmwareMidi(juce::MidiBuffer* hostOutput,int samplePosition) {
    // Pause and resume share one assembler. Older idle frames go out first.
    const auto emit=[&](const NativeSysexPorts::Frame& frame) {
        if(!hostOutput->addEvent(frame.bytes.data(),int(frame.size),std::max(0,samplePosition)))
            hostSysExDrops.fetch_add(1,std::memory_order_relaxed);
    };
    if(hostOutput && hostFrameCount) {
        idleHostMidi.swapWith(*hostOutput);
        hostFrameCount=0;idleHostMidi.clear();
    }
    transferInProgress=false;
    std::uint8_t byte=0;
    for(unsigned i=0;i<maxTxBytesPerBlock && session.takeMidiOut(byte);++i) {
        transferInProgress=true;
        if(const auto* frame=nativeSysex.outputByte(byte,sysexGeneration)) {
            if(hostOutput)emit(*frame);
            // A factory bank fits. If the host remains paused beyond capacity,
            // retain the oldest frames; direct MIDI and capture continue.
            else if(hostFrameCount<hostFrameCapacity) {
                // Allocate on the idle worker. Leave room for the 4096-byte
                // drain (plus JUCE event headers) on the first resumed callback.
                if(!hostFrameCount) {
                    const auto maxEvent=frame->bytes.size()+midiHeaderBytes;
                    // Shortest possible frame is F0 F7. Allow one additional
                    // full frame that started before the current drain.
                    const auto liveBytes=maxTxBytesPerBlock*(1+midiHeaderBytes/2)+maxEvent;
                    idleHostMidi.ensureSize(hostFrameCapacity*maxEvent+liveBytes);
                }
                if(idleHostMidi.addEvent(frame->bytes.data(),int(frame->size),0)) ++hostFrameCount;
                else hostSysExDrops.fetch_add(1,std::memory_order_relaxed);
            }
            else hostSysExDrops.fetch_add(1,std::memory_order_relaxed);
        }
    }
}
juce::AudioProcessorEditor* U110Processor::createEditor() {return new U110Editor(*this);}
void U110Processor::getStateInformation(juce::MemoryBlock& dest) {
    const auto saved=session.projectSave(masterGain);
    const auto savedAt=wrapperType==wrapperType_Standalone?juce::Time::currentTimeMillis():0;
    u110::encodeProjectState(saved.folder,saved.firmware,saved.gain,saved.memory.get(),dest,savedAt,saved.cards);
}
void U110Processor::setStateInformation(const void* data,int size) {
    restoreState(data,size,{});
}

void U110Processor::loadStateFile(const juce::File& file) {
    juce::FileInputStream stream(file);
    const auto size=stream.getTotalLength();
    juce::MemoryBlock data;
    if(!stream.openedOk() || size<=0 || size>u110::projectStateLimit ||
       stream.readIntoMemoryBlock(data,static_cast<ssize_t>(size))!=size) {
        session.reportError("State restore failed: could not read "+file.getFileName().toStdString(),LoaderFailure::Restore);
        return;
    }
    restoreState(data.getData(),int(data.getSize()),file.getFileName());
}

void U110Processor::restoreState(const void* data,int size,const juce::String& fileName) {
    u110::ProjectState state;
    std::string error;
    if(!u110::decodeProjectState(data,size,state,error)) {
        session.reportError("State restore failed: "+error,LoaderFailure::Restore);
        return;
    }
    if(wrapperType==wrapperType_Standalone) {
        const bool startup=firstStandaloneRestore.exchange(false);
        if(startup && fileName.isEmpty() && state.savedAtMs==0)
            state.savedAtMs=standaloneSettingsFile().getLastModificationTime().toMilliseconds();
    }
    std::optional<RestoreOrigin> origin;
    if(!state.romFolder.empty() || state.memory)
        origin=RestoreOrigin{state.savedAtMs,fileName.replaceCharacters("\r\n\t","   ").toStdString()};
    session.request(state.romFolder,state.memory,state.firmware,LoaderSession::RomLoad::Restore,
                    std::move(origin),std::move(state.cards),state.volume);
}
namespace u110 {
void loadStandaloneStateFile(juce::AudioProcessor& processor,const juce::File& file) {
    // The standalone wrapper is built specifically for U110Processor.
    static_cast<U110Processor&>(processor).loadStateFile(file);
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {return new U110Processor({},romConfigFile());}
