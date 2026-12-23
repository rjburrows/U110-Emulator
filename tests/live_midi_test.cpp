#include "fixture_path.h"
#include "PluginProcessor.h"
#include "LiveMidiTransfer.h"
#include "sysex_live.h"
#include "rom_catalog.h"
#include <iostream>
#include <mutex>
#include <chrono>
#include <cmath>
#include <ctime>
#if JUCE_MAC
#include <malloc/malloc.h>
#endif
#if JUCE_MAC
#include <CoreMIDI/CoreMIDI.h>
#endif
namespace {
using Clock=std::chrono::steady_clock;
#if JUCE_MAC
malloc_statistics_t heapStats() {
    malloc_statistics_t stats{};
    malloc_zone_statistics(nullptr,&stats);
    return stats;
}
#endif
unsigned checks=0;void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
struct Peer:juce::MidiInputCallback {
    std::mutex mutex;std::vector<u110::Bytes> packets;
    void handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage& m)override{if(m.isSysEx()){std::lock_guard<std::mutex> lock(mutex);packets.emplace_back(m.getRawData(),m.getRawData()+m.getRawDataSize());}}
    std::vector<u110::Bytes> get(){std::lock_guard<std::mutex> lock(mutex);return packets;}
    void clear(){std::lock_guard<std::mutex> lock(mutex);packets.clear();}
};
struct SoftwareMidi final:MidiTransferBackend {
    Peer& peer;std::mutex mutex;juce::MidiInputCallback* callback=nullptr;bool active=false;std::atomic<bool> connected{true},outputConnected{true};
    std::atomic<bool> refuseInput{false},refuseOutput{false},throwOnOpen{false};
    explicit SoftwareMidi(Peer& p):peer(p){}
    std::function<void()> beforeSend;
    struct Input:MidiInputConnection{SoftwareMidi& owner;Input(SoftwareMidi& o):owner(o){}~Input(){std::lock_guard<std::mutex> lock(owner.mutex);owner.active=false;owner.callback=nullptr;}void start()override{std::lock_guard<std::mutex> lock(owner.mutex);owner.active=true;}void stop()override{std::lock_guard<std::mutex> lock(owner.mutex);owner.active=false;}};
    struct Output:MidiOutputConnection {
        SoftwareMidi& owner;
        explicit Output(SoftwareMidi& midi):owner(midi) {}
        void send(const juce::MidiMessage& message) override {
            if(owner.beforeSend) owner.beforeSend();
            owner.peer.handleIncomingMidiMessage(nullptr,message);
        }
    };
    bool available(const juce::String& id,bool input)override{return input?(connected.load() && id=="virtual-input"):(outputConnected.load() && id=="virtual-output");}
    std::unique_ptr<MidiInputConnection> openInput(const juce::String&,juce::MidiInputCallback* cb)override{if(throwOnOpen.exchange(false)) throw std::runtime_error("MIDI backend exception");if(refuseInput.load())return {};std::lock_guard<std::mutex> lock(mutex);callback=cb;return std::make_unique<Input>(*this);}
    std::unique_ptr<MidiOutputConnection> openOutput(const juce::String&)override{if(refuseOutput.load())return {};return std::make_unique<Output>(*this);}
    void inject(const juce::MidiMessage& m){std::lock_guard<std::mutex> lock(mutex);if(active && callback)callback->handleIncomingMidiMessage(nullptr,m);}
};
template<class F>void until(F f,const char* why){const auto end=Clock::now()+std::chrono::seconds(120);while(!f() && Clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(5));check(f(),why);}
void done(LiveMidiTransfer& transfer){until([&]{return !transfer.view().busy;},"Virtual MIDI transfer completed within deadline");}
void armed(LiveMidiTransfer& transfer){until([&]{return transfer.view().message.find("armed")!=std::string::npos;},"Virtual receive armed before sending");}
void transmit(const std::function<void(const juce::MidiMessage&)>& send,const std::vector<u110::SysexPacket>& packets){for(const auto& p:packets){auto b=u110::encodeSysex({p});send(juce::MidiMessage(b.data(),int(b.size())));std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
u110::Bytes combine(const std::vector<u110::Bytes>& packets){u110::Bytes b;for(const auto& p:packets)b.insert(b.end(),p.begin(),p.end());return b;}
}
void testMidiWorkerRecovery() {
    Peer peer;
    MidiActivity activity;
    auto backend=std::make_shared<SoftwareMidi>(peer);
    NativeSysexPorts ports(activity,backend);
    backend->throwOnOpen=true;
    ports.configure("virtual-input","virtual-output");
    until([&]{return ports.view().inputError;},"MIDI exception is reported");
    const auto failure=ports.view().message;
    check(failure.find("open MIDI input")!=std::string::npos &&
          failure.find("MIDI backend exception")!=std::string::npos,
          "Preserve backend error and operation before retry");
    ports.configure("virtual-input","virtual-output");
    until([&]{return ports.view().inputOpen && ports.view().outputOpen;},"MIDI worker recovers");
    ports.audioGeneration(1);
    for(int pass=0;pass<3;++pass) {
        ports.clearCapture();
        for(int i=0;i<16;++i) {
            ports.outputByte(0xf0,1);
            ports.outputByte(0x41,1);
            ports.outputByte(0xf7,1);
        }
        until([&]{return ports.capturedSize()==48;},"Repeated captures finish without stale data");
    }
}

// A host can deliver a truncated echo of the same transfer before CoreMIDI.
void testDirectInput(LoaderSession::WorkerHooks hooks,const char* directory,const char* midiPath,
                     juce::AudioProcessor::WrapperType wrapper,bool safe) {
    Peer peer;
    auto backend=std::make_shared<SoftwareMidi>(peer);
    juce::AudioProcessor::setTypeOfNextNewPlugin(wrapper);
    U110Processor processor(backend,{},std::move(hooks));
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    processor.session.request(directory ? directory : fixturePath("synthetic"));
    until([&]{return !processor.session.view().busy;},"AU fixture boot");
    check(processor.session.view().loaded,"AU fixture ROMs loaded");
    processor.prepareToPlay(48000,256);
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    const auto render=[&](int blocks) {
        while(blocks--) {
            processor.processBlock(audio,midi);
            midi.clear();
            check(!processor.session.audioFault(),"Direct input keeps AU running");
        }
    };
    render(1);
    auto& ports=processor.nativeSysex;
    ports.configure("virtual-input",{});
    until([&]{return ports.view().inputOpen;},"Direct AU input opened");
    ports.setSafePacing(safe);
    const bool au=wrapper==juce::AudioProcessor::wrapperType_AudioUnit;
    const juce::uint8 fragment[]={0xf0,0x41,0x0f};
    if(au) midi.addEvent(fragment,3,0);
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(91)),1);
    render(2);
    const auto inject=[&](const u110::Bytes& bytes) {
        backend->inject(juce::MidiMessage(bytes.data(),int(bytes.size())));
    };
    if(!midiPath) {
        const u110::Bytes frame{0xf0,0x41,0x0f,0x23,0xf7};
        inject(frame);
        NativeSysexPorts::Packet packet;
        check(ports.popInput(packet) && packet.size==frame.size() && !ports.view().inputError,
              "Truncated AU event blocked the selected direct MIDI input");
        LoaderSession::MemoryState live;
        check(processor.session.nativeMemoryState(live) && live.memory.backup[0x100]==91,
              "AU notes still reach firmware with direct SysEx selected");
        for(int i=0;i<2;++i) midi.addEvent(frame.data(),int(frame.size()),255);
        render(1);
        check(!ports.hasPendingInput(),"Whole host echoes must not duplicate direct packets");
        ports.configure({},"virtual-output");
        until([&]{return ports.view().outputOpen;},"Direct input deselected");
        midi.addEvent(fragment,3,0);
        render(1);
        for(int i=0;i<200 && !ports.view().inputError;++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(ports.view().inputError,"Host-only invalid input is still diagnosed");
        return;
    }
    juce::FileInputStream stream(juce::File::createFileWithoutCheckingPath(juce::String::fromUTF8(midiPath)));
    juce::MidiFile file;
    check(stream.openedOk() && file.readFrom(stream),"Read external MIDI file");
    u110::Bytes expected;
    for(int t=0;t<file.getNumTracks();++t) {
        const auto* track=file.getTrack(t);
        for(int i=0;i<track->getNumEvents();++i) {
            const auto& message=track->getEventPointer(i)->message;
            const auto* bytes=message.getRawData();
            if(message.isSysEx() && message.getRawDataSize()==138 && bytes[1]==0x41 &&
               bytes[3]==0x23 && bytes[4]==0x12 && bytes[5]==1)
                expected.insert(expected.end(),bytes,bytes+138);
        }
    }
    const auto patch=u110::parsePatchFile(expected);
    check(patch.temporary && patch.packets.size()==2,"One U-110 temporary patch required");
    midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
    render(20);
    const auto id=patch.packets.front().device;
    const u110::Bytes request{0xf0,0x41,id,0x23,0x11,1,1,0,0,2,0,124,0xf7};
    const auto query=[&] {
        ports.clearCapture();
        inject(request);
        render(140);
        for(int i=0;i<200 && ports.capturedSize()<expected.size();++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(ports.capturedSize()==expected.size(),"RQ1 readback timed out");
        return ports.capturedSysex();
    };
    check(query()!=expected,"Fixture must start with a different patch");
    for(const auto& packet:patch.packets) {
        const auto bytes=u110::encodeSysex({packet});
        if(au) midi.addEvent(bytes.data(),int(bytes.size()),0);
        inject(bytes);
        render(20);
    }
    render(60);
    check(query()==expected,"Firmware readback must match both original DT1 messages");
    check(ports.view().received==4 && !ports.view().inputError,"Two writes and two read requests");
    std::cout<<"PASS: byte-exact firmware readback via simulated direct input, "
             <<(au?"AU":"standalone")<<", safe pacing "<<(safe?"on":"off")<<"\n";
}

void testAuDirectInput(LoaderSession::WorkerHooks hooks,const char* directory,const char* midiPath) {
    testDirectInput(std::move(hooks),directory,midiPath,juce::AudioProcessor::wrapperType_AudioUnit,false);
    if(midiPath) {
        testDirectInput({},directory,midiPath,juce::AudioProcessor::wrapperType_AudioUnit,true);
        testDirectInput({},directory,midiPath,juce::AudioProcessor::wrapperType_Standalone,false);
    }
}

void runIdleCpuProbe(const char* romDirectory) {
    for(int count:{1,16}) {
        Peer peer;
        std::vector<std::unique_ptr<U110Processor>> processors;
        for(int i=0;i<count;++i) {
            auto processor=std::make_unique<U110Processor>(std::make_shared<SoftwareMidi>(peer));
            processor->session.request(romDirectory);
            until([&]{return !processor->session.view().busy;}, "ROM load completed");
            check(processor->session.view().loaded,"Idle CPU probe requires a loaded instance");
            processors.push_back(std::move(processor));
        }
        for(bool open:{false,true}) {
            for(auto& processor:processors) {
                if(open) processor->nativeSysex.configure("virtual-input","virtual-output");
                if(open) until([&]{return processor->nativeSysex.view().inputOpen;},"Software input opened");
            }
            std::this_thread::sleep_for(std::chrono::seconds(3));
            const auto cpu=std::clock();
            const auto start=Clock::now();
            std::this_thread::sleep_for(std::chrono::seconds(3));
            const double seconds=std::chrono::duration<double>(Clock::now()-start).count();
            std::cout<<count<<" idle instances, software ports "<<(open?"open":"closed")
                     <<": "<<100.*double(std::clock()-cpu)/CLOCKS_PER_SEC/seconds<<"% of one CPU core\n";
        }
    }
}
void runLiveMidiTests(const char* romDirectory,bool coreMidi){
#if JUCE_MAC
    if(coreMidi){MIDIClientRef client=0;const auto result=MIDIClientCreate(CFSTR("U110 isolated virtual test availability"),nullptr,nullptr,&client);if(result==kMIDINoConnection){std::cout<<"SKIP: CoreMIDI server unavailable (-10833); OS port routing remains unvalidated.\n";return;}check(result==noErr,"CoreMIDI availability probe failed");MIDIClientDispose(client);}
#endif
    checks=0;MidiPacketQueue bounded;std::uint8_t packet[138]{};for(unsigned i=0;i<128;++i)check(bounded.push(packet,138),"Fixed MIDI receive queue accepts exactly one full bank");check(!bounded.push(packet,138),"Fixed queue rejects overflow without allocation");u110::Bytes copied;check(bounded.pop(copied) && copied.size()==138 && bounded.push(packet,138),"Queue drain returns bounded slot ownership");Peer peer;auto software=coreMidi?std::shared_ptr<SoftwareMidi>{}:std::make_shared<SoftwareMidi>(peer);

    auto images=u110::loadRoms(romDirectory,u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));std::vector<u110::Bytes>w;for(unsigned i=1;i<5;++i)w.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(w));
    u110::NativeEngine fixture(roms);float l[256],r[256];const auto render=[&]{for(unsigned i=0;i<38;++i)fixture.render(l,r,256,48000,.75f);};for(auto bit:{1u,3u,5u,3u,3u,5u,5u,4u}){fixture.panelInput(0,1u<<bit);render();}check(fixture.panelFrame().lcd.row(1).find("OFF")!=std::string::npos,"Virtual hardware bank fixture unlocked through firmware panel");for(unsigned i=0;i<8 && fixture.panelFrame().lcd.row(0).find("P-")!=0;++i){fixture.panelInput(0,2);render();}
    U110Processor p(software);LiveMidiTransfer transfer(p.session,p.midiActivity,software);p.session.request(romDirectory,std::make_shared<const u110::BatteryImage>(fixture.batteryImage()));until([&]{return !p.session.view().busy;},"Native processor prepared for virtual MIDI tests");check(p.session.view().loaded,"Virtual MIDI tests use actual ROM firmware");p.prepareToPlay(48000,128);
    std::atomic<bool> running{true},healthy{true};std::atomic<unsigned> callbacks{0};std::thread audio([&]{juce::AudioBuffer<float> block(2,128);juce::MidiBuffer midi;while(running.load()){p.processBlock(block,midi);if(!std::isfinite(block.getMagnitude(0,128)) || p.session.audioFault())healthy.store(false);++callbacks;}});struct Join{std::atomic<bool>& run;std::thread& thread;~Join(){run.store(false);if(thread.joinable())thread.join();}}join{running,audio};
    std::unique_ptr<juce::MidiInput> peerInput;std::unique_ptr<juce::MidiOutput> peerOutput;juce::String inputId="virtual-input",outputId="virtual-output";
    if(coreMidi){const auto unique=juce::String(juce::Time::getHighResolutionTicks());const auto rxName="U110-test-destination-"+unique,txName="U110-test-source-"+unique;
        peerInput=juce::MidiInput::createNewDevice(rxName,&peer);peerOutput=juce::MidiOutput::createNewDevice(txName);check(bool(peerInput) && bool(peerOutput),"Created private CoreMIDI virtual ports");peerInput->start();inputId.clear();outputId.clear();
        until([&]{for(const auto& d:juce::MidiInput::getAvailableDevices())if(d.name==txName)inputId=d.identifier;for(const auto& d:juce::MidiOutput::getAvailableDevices())if(d.name==rxName)outputId=d.identifier;return inputId.isNotEmpty() && outputId.isNotEmpty();},"Only uniquely named virtual endpoints selected");
    }
    const std::function<void(const juce::MidiMessage&)> sendToPlugin=[&](const auto& message){if(coreMidi)peerOutput->sendMessageNow(message);else software->inject(message);};
    check(!transfer.view().busy && peer.get().empty(),"Creating ports does not automatically send or receive");
    LiveMidiJob job;job.action=LiveMidiAction::Send;job.output=outputId;job.input=inputId;job.device=3;const auto before=callbacks.load();check(transfer.start(job),"Virtual current-patch send started");done(transfer);check(transfer.view().progress==1 && callbacks.load()>before,"MIDI send completes while audio callbacks continue");auto sent=peer.get();check(sent.size()==2,"Virtual endpoint received two paced DT1 packets");auto patch=u110::parsePatchFile(combine(sent));check(patch.temporary && patch.packets[0].device==3,"Outgoing data/checksum use selected hardware channel");
    check(p.midiActivity.snapshot().all==0,"Outgoing dump and internal firmware activity do not flash MIDI input");
    for(auto& packet:patch.packets)packet.device=15;patch.packets[0].data[8]=2;job.device=15;job.action=LiveMidiAction::Receive;check(transfer.start(job),"Manual virtual receive started");armed(transfer);
    const auto activityBefore=p.midiActivity.snapshot();sendToPlugin(juce::MidiMessage::noteOn(2,60,juce::uint8(100)));sendToPlugin(juce::MidiMessage::midiClock());
    until([&]{const auto a=p.midiActivity.snapshot();return a.all>=activityBefore.all+2 && a.channels[1]>activityBefore.channels[1];},"Selected utility input reports channel and realtime activity before filtering");
    const auto beforeDump=p.midiActivity.snapshot();transmit(sendToPlugin,patch.packets);done(transfer);
    check(p.midiActivity.snapshot().all>=beforeDump.all+2 && p.midiActivity.snapshot().channels==beforeDump.channels,"Incoming SysEx flashes global activity without channel activity");check(transfer.view().message.find("verified")!=std::string::npos && p.session.view().boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"CoreMIDI receive applies edited temporary patch through original firmware");
    peer.clear();job.action=LiveMidiAction::Request;check(transfer.start(job),"Virtual RQ1 request started");until([&]{return !peer.get().empty();},"Virtual hardware received dump request");const auto query=peer.get().front();check(query.size()==13 && query[4]==0x11 && query[5]==1 && query[6]==1,"RQ1 carries native temporary address and request framing");patch.packets[0].data[8]=1;transmit(sendToPlugin,patch.packets);done(transfer);check(p.session.view().boot->lcd.row(0).find("Ac.Piano")!=std::string::npos && transfer.view().message.find("verified")!=std::string::npos,"Requested virtual dump restores the piano and verifies firmware read-back");
    const auto stable=p.session.view().boot;job.action=LiveMidiAction::Receive;check(transfer.start(job),"Checksum failure receive started");armed(transfer);auto bad=u110::encodeSysex({patch.packets[0]});bad[136]^=1;sendToPlugin(juce::MidiMessage(bad.data(),int(bad.size())));done(transfer);check(transfer.view().message.find("checksum")!=std::string::npos && p.session.view().boot==stable,"Bad wire checksum preserves active bank");
    check(transfer.start(job),"Incomplete receive started");armed(transfer);transmit(sendToPlugin,{patch.packets[0]});transfer.cancel();done(transfer);check(p.session.view().boot==stable,"Cancelled partial wire dump never applies");
    peer.clear();job.action=LiveMidiAction::Send;job.bank=true;check(transfer.start(job),"Full virtual stored-bank send started");done(transfer);auto bank=u110::parsePatchFile(combine(peer.get()));check(bank.patches==64 && peer.get().size()==128,"All 128 bank packets traverse real CoreMIDI virtual ports");
    bank.packets[0].data[8]=2;job.action=LiveMidiAction::Receive;check(transfer.start(job),"Full virtual bank receive started");armed(transfer);transmit(sendToPlugin,bank.packets);done(transfer);check(transfer.view().message.find("verified")!=std::string::npos,"Full virtual bank is read back through firmware before commit");auto restored=u110::parsePatchFile(u110::exportPatchFile(*roms,*p.session.view().bootMemory,true));check(restored.packets[0].data[8]==2,"Received stored-bank edit survives native cold startup");
    peer.clear();job.action=LiveMidiAction::Send;check(transfer.start(job),"Bank send cancellation started");until([&]{return !peer.get().empty();},"At least one bank packet sent before cancel");transfer.cancel();done(transfer);check(peer.get().size()<128,"Cancel stops remaining hardware bank packets");
    job.action=LiveMidiAction::Receive;job.bank=false;check(transfer.start(job),"Disconnect test receive started");armed(transfer);const auto disconnectBank=p.session.view().boot;if(coreMidi)peerOutput.reset();else software->connected.store(false);done(transfer);check(transfer.view().message.find("disconnected")!=std::string::npos && p.session.view().boot==disconnectBank,"MIDI disconnection discards receive without replacing bank");
    running.store(false);audio.join();check(healthy.load(),"Virtual transfers preserve finite healthy native audio callbacks");p.releaseResources();std::cout<<"PASS: "<<checks<<(coreMidi?" CoreMIDI virtual SysEx checks; no physical endpoints opened\n":" in-memory virtual MIDI transfer checks; retained offline-candidate regression\n");
}

void runNativePortTests(const char* directory,const char* factoryDump){
    checks=0;Peer peer;auto backend=std::make_shared<SoftwareMidi>(peer);MidiActivity activity;NativeSysexPorts ports(activity,backend);
    check(ports.view().input.isEmpty() && ports.view().output.isEmpty(),"Native ports start disconnected");ports.audioGeneration(1);ports.configure("virtual-input","virtual-output");until([&]{return ports.view().inputOpen && ports.view().outputOpen;},"Native direct ports open on worker");
    backend->refuseInput=true;
    backend->refuseOutput=true;
    ports.configure("virtual-input","virtual-output");
    until([&]{const auto view=ports.view();return view.inputError && view.outputError;},
          "Advertised MIDI ports can fail to open");
    const auto openFailure=ports.view();
    check(!openFailure.inputOpen && !openFailure.outputOpen &&
          openFailure.message.find("Could not open the selected MIDI input")!=std::string::npos &&
          openFailure.message.find("Could not open the selected MIDI output")!=std::string::npos,
          "Open failures identify each port and its recovery action");
    backend->refuseInput=false;
    backend->refuseOutput=false;
    ports.configure("virtual-input","virtual-output");
    until([&]{const auto view=ports.view();return view.inputOpen && view.outputOpen && !view.inputError && !view.outputError;},
          "Reselecting the ports clears both open failures");
    const std::uint8_t message[]={0xf0,0x41,0x0f,0x23,0xf7};NativeSysexPorts::Packet packet;
    backend->inject(juce::MidiMessage::noteOn(2,60,juce::uint8(100)));backend->inject(juce::MidiMessage(message,5));until([&]{return ports.view().received==1;},"Direct callback queues one SysEx frame");check(ports.popInput(packet) && packet.size==5 && packet.generation==1,"Only SysEx enters firmware FIFO");check(activity.snapshot().all==2 && activity.snapshot().channels[1]==1,"All direct inbound messages count toward indicators");
    check(ports.hostInput(message,5),"Host SysEx enters bounded FIFO");ports.audioGeneration(2);check(!ports.popInput(packet),"Boot generation discards old host input");
    for(unsigned i=0;i<128;++i)check(ports.hostInput(message,5),"Native host FIFO holds 128 complete frames");check(!ports.hostInput(message,5) && !ports.popInput(packet),"Overflow stops receive instead of applying queued fragments");ports.resetInput();until([&]{return !ports.view().inputError && ports.view().inputOpen;},"Reset reopens input");
    if (directory) {
        {
            std::lock_guard<std::mutex> lock(backend->mutex);
            check(backend->active && backend->callback, "Reset has reopened the direct input");
            backend->callback->handlePartialSysexMessage(nullptr, message, 3, 0);
            check(ports.inputInFlight(), "Partial direct SysEx blocks resume before F7");
            backend->callback->handleIncomingMidiMessage(nullptr, juce::MidiMessage::midiClock());
        }
        const auto end = Clock::now() + std::chrono::seconds(7);
        while (!ports.view().inputError && Clock::now() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        check(ports.view().message.find("timed out") != std::string::npos,
              "Partial direct input expires without F7 despite interleaved clock");
        const auto previous = ports.interruption();
        ports.resetInput();
        until([&]{return !ports.view().inputError && ports.view().inputOpen;}, "Timeout reset");
        check(ports.interruption() && ports.interruption() != previous && !ports.acknowledge(previous),
              "Timeout interruption survives reset and invalidates earlier confirmation");
    }
    // Wait for the new epoch before accepting another transfer.
    std::this_thread::sleep_for(std::chrono::milliseconds(30));check(!ports.popInput(packet) && ports.hostInput(message,5) && ports.popInput(packet),"Reset drops previous transfer and accepts a new complete frame");check(ports.view().outputOpen,"Input reset retains output route");
    for(unsigned i=0;i<128;++i) {
        const std::uint8_t tagged[]={0xf0,static_cast<std::uint8_t>(i),0xf7};
        backend->inject(juce::MidiMessage(tagged,3));
    }
    for(unsigned i=0;i<128;++i)
        check(ports.popInput(packet) && packet.size==3 && packet.bytes[1]==i,
              "Direct callback FIFO preserves frame order");
    for(unsigned i=0;i<129;++i)backend->inject(juce::MidiMessage(message,5));
    until([&]{return ports.view().inputError;},"Direct FIFO overflow is reported");
    check(ports.view().message.find("SysEx input queue overflow")!=std::string::npos &&
          ports.view().message.find("Reset input")!=std::string::npos,
          "Queue overflow reports its reason and the input reset action");
    check(!ports.popInput(packet) && !ports.hasPendingInput(),
          "Direct FIFO overflow drops the failed transfer");
    ports.resetInput();
    until([&]{return !ports.view().inputError && ports.view().inputOpen;},
          "Direct input reopens after overflow");
    backend->inject(juce::MidiMessage(message,5));
    check(ports.popInput(packet) && packet.size==5 && packet.generation==2,
          "Direct input accepts a fresh frame after overflow reset");
    ports.inputRejected();
    until([&]{return ports.view().inputError;},"Firmware rejection stops incoming SysEx");
    check(ports.view().message.find("firmware could not accept")!=std::string::npos &&
          ports.view().message.find("Reset input")!=std::string::npos && ports.view().outputOpen,
          "Firmware rejection has its own reason and leaves MIDI output available");
    ports.resetInput();
    until([&]{const auto view=ports.view();return !view.inputError && view.inputOpen;},
          "Reset input clears firmware rejection");
    backend->inject(juce::MidiMessage(message,5));
    check(ports.popInput(packet) && packet.size==5,"Input receives fresh frames after firmware rejection recovery");
    backend->connected=false;
    backend->outputConnected=false;
    until([&]{const auto view=ports.view();return view.inputError && view.outputError;},
          "Both disconnected ports are reported");
    const auto disconnected=ports.view().message;
    check(disconnected.find("MIDI input disconnected")!=std::string::npos &&
          disconnected.find("MIDI output disconnected")!=std::string::npos,
          "Port disconnection keeps both route-specific recovery messages");
    backend->connected=true;
    backend->outputConnected=true;
    ports.configure("virtual-input","virtual-output");
    until([&]{const auto view=ports.view();return view.inputOpen && view.outputOpen && !view.inputError && !view.outputError;},
          "Reselecting restored ports clears the disconnect faults");
    check(!ports.outputByte(0xf0,1) && !ports.outputByte(0x41,1) && !ports.outputByte(0xf7,2),
          "Firmware output frames cannot span a boot generation");
    for(unsigned i=0;i<4;++i)check(!ports.outputByte(message[i],2),"Only complete firmware SysEx reaches fan-out");
    check(!ports.outputByte(0xf8,2),"Realtime interleave leaves the firmware frame pending");
    const auto* frame=ports.outputByte(message[4],2);
    check(frame && u110::Bytes(frame->bytes.begin(),frame->bytes.begin()+frame->size)==u110::Bytes(message,message+5),
          "A single assembly supplies the exact frame to the host");
    until([&]{return peer.get().size()==1;},"Firmware byte stream assembles into an unchanged output frame");check(peer.get()[0]==u110::Bytes(message,message+5),"Output preserves exact firmware bytes");
    ports.configure({},{});for(auto b:message)ports.outputByte(b,2);until([&]{return !ports.view().inputOpen && !ports.view().outputOpen;},"None closes routes");std::this_thread::sleep_for(std::chrono::milliseconds(200));check(peer.get().size()==1,"None immediately prevents further output");
    ports.clearCapture();
    for(auto b:message) ports.outputByte(b,2);
    until([&]{return ports.capturedSize()==5;},"File capture works with direct output set to None");
    check(ports.capturedSysex()==u110::Bytes(message,message+5) && peer.get().size()==1,
          "Disconnected output captures exactly the original firmware frame");
    for(unsigned i=0;i<20;++i){ports.configure("virtual-input","virtual-output");ports.configure({},{});}std::this_thread::sleep_for(std::chrono::milliseconds(100));check(!ports.view().inputOpen && !ports.view().outputOpen,"Rapid reconfiguration cannot reopen superseded ports");
    {
        ports.audioGeneration(3);
#if JUCE_MAC
        const auto baseline=heapStats().size_in_use;
#endif
        u110::Bytes shortFrames;
        for(unsigned i=0;i<8192;++i) shortFrames.insert(shortFrames.end(),{0xf0,0xf7});
        check(ports.replayFile(std::move(shortFrames)),"Accept 8192 short frames");
#if JUCE_MAC
        const auto queued=heapStats().size_in_use;
#endif
        for(unsigned i=0;i<8192;++i) {
            const auto deadline=Clock::now()+std::chrono::seconds(3);
            while(!ports.popInput(packet)) {
                check(Clock::now()<deadline,"Worker refills the short-frame queue");
                std::this_thread::yield();
            }
            check(packet.size==2 && bool(packet.replayEnd)==(i==8191),"Short frames delivered in order");
        }
        check(ports.fileReplayActive(),"Dequeue is not firmware completion");
        ports.finishReplay(packet.replayEnd);
        check(!ports.fileReplayActive(),"Short-frame replay completes");
#if JUCE_MAC
        const auto finished=heapStats().size_in_use;
        std::cout<<"8192 short frames, process heap delta: "<<int64_t(queued)-int64_t(baseline)
                 <<" bytes queued, "<<int64_t(finished)-int64_t(baseline)<<" bytes after drain\n";
#endif
        u110::Bytes cancel;
        for(unsigned i=0;i<256;++i) cancel.insert(cancel.end(),{0xf0,0xf7});
        check(ports.replayFile(cancel),"Second file starts");
        until([&]{return ports.hasPendingInput();},"Replay begins before reset");
        ports.resetInput();
        check(!ports.fileReplayActive() && !ports.popInput(packet),"Reset discards staged and queued file frames");
    }
    ports.configure("virtual-input","virtual-output");
    until([&]{return ports.view().outputOpen;},"Output reopens for partial-frame test");
    ports.outputByte(0xf0,3);
    ports.configure("virtual-input","virtual-output");
    until([&]{return ports.view().outputOpen;},"Route change completes mid-frame");
    ports.outputByte(0x41,3);
    ports.outputByte(0xf7,3);
    for(auto byte:message) ports.outputByte(byte,3);
    until([&]{return peer.get().size()>=2;},"New route receives a fresh complete frame");
    check(peer.get().size()==2 && peer.get().back()==u110::Bytes(message,message+5),
          "A partially assembled frame never crosses output routes");
    {
        Peer delayedPeer;
        auto delayedBackend=std::make_shared<SoftwareMidi>(delayedPeer);
        std::atomic<bool> reading{false},readFinished{false},sending{false},sendFinished{false};
        delayedBackend->beforeSend=[&] {
            sending.store(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            sendFinished.store(true);
        };
        NativeSysexPorts delayed(activity,delayedBackend,nullptr,[&](const juce::File&) {
            reading.store(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(900));
            readFinished.store(true);
            return u110::Bytes{0xf0,0x41,0xf7};
        });
        delayed.audioGeneration(4);
        delayed.configure({},"virtual-output");
        until([&]{return delayed.view().outputOpen;},"Open slow MIDI test route");
        check(delayed.queueReplayFile(juce::File::getSpecialLocation(juce::File::tempDirectory)
                                     .getChildFile("u110-delayed-test.syx")),"Queue delayed file read");
        until([&]{return reading.load();},"Replay reader starts");
        for(auto byte:message) delayed.outputByte(byte,4);
        until([&]{return sending.load();},"Outbound SysEx starts during slow file read");
        delayed.configure({},{});
        check(!delayed.view().outputOpen && !sendFinished.load(),"Slow backend send leaves UI port state responsive");
        until([&]{return delayedPeer.get().size()==1;},"In-flight send completes on its original route");
        check(!readFinished.load(),"Outbound frame completes before disk read finishes");
        delayed.outputByte(0xf0,4);
        delayed.clearCapture();
        delayed.outputByte(0x41,4);
        delayed.outputByte(0xf7,4);
        for(auto byte:message) delayed.outputByte(byte,4);
        until([&] { return delayed.capturedSize() == sizeof(message); },
              "Clear Capture discards a pre-clear partial frame");
        until([&] { return readFinished.load(); }, "Cancelled file read finishes");
        check(!delayed.fileReplayActive() && !delayed.popInput(packet),
              "A route change discards a late file-read result");
    }
    // Exercise asynchronous error reporting without opening physical devices.
    {
        auto invalidFile = [&](u110::Bytes bytes, const char* expected) {
            NativeSysexPorts reader(activity, backend, nullptr, [&](const juce::File&) { return bytes; });
            reader.audioGeneration(1);
            check(reader.queueReplayFile(
                      juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("invalid.syx")),
                  "Queue validation fixture");
            until([&] { return reader.view().message.find(expected) != std::string::npos; },
                  "Report distinct SysEx validation failure");
            check(!reader.fileReplayActive() && !reader.popInput(packet), "Reject whole invalid file");
        };
        invalidFile({}, "empty");
        invalidFile({0x41, 0xf7}, "Missing F0");
        invalidFile({0xf0, 0x41}, "Missing F7");
        invalidFile({0xf0, 0x90, 0xf7}, "Unexpected MIDI status");
        invalidFile(u110::Bytes(NativeSysexPorts::fileLimit + 1), "1 MiB");
        u110::Bytes oversized(267, 0);
        oversized.front() = 0xf0;
        oversized.back() = 0xf7;
        invalidFile(oversized, "266 bytes");
        NativeSysexPorts broken(activity, backend, nullptr, [](const juce::File&) -> u110::Bytes {
            throw std::runtime_error("Read failed");
        });
        broken.audioGeneration(1);
        check(broken.queueReplayFile(
                  juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("broken.syx")),
              "Queue read error fixture");
        until([&] { return broken.view().message.find("Cannot read") != std::string::npos; },
              "Distinguish file I/O failure from invalid data");
    }
    if(!directory){std::cout<<"PASS: "<<checks<<" bounded native port checks; no ROMs required\n";return;}
    Peer livePeer;auto liveBackend=std::make_shared<SoftwareMidi>(livePeer);U110Processor processor(liveBackend);check(!processor.session.requestBoot(false),"Boot requires loaded ROMs");processor.session.request(directory);until([&]{return !processor.session.view().busy;},"Native session loads");check(processor.session.view().loaded,"Native SysEx uses original ROMs");processor.prepareToPlay(48000,256);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
    u110::Bytes hostReply;
    const auto block=[&]{
        processor.processBlock(audio,midi);
        check(!processor.session.audioFault(),"Native wire traffic leaves CPU healthy");
        for(const auto event:midi) {
            check(event.numBytes>=2 && event.data[0]==0xf0 && event.data[event.numBytes-1]==0xf7,
                  "Host output carries a complete firmware SysEx message");
            hostReply.insert(hostReply.end(),event.data,event.data+event.numBytes);
        }
        midi.clear();
    };block();processor.nativeSysex.configure("virtual-input","virtual-output");until([&]{return processor.nativeSysex.view().inputOpen && processor.nativeSysex.view().outputOpen;},"Live processor routes open");
    const auto pump=[&](unsigned ms){for(unsigned i=0;i<(ms*48+255)/256;++i)block();};
    const auto waitPackets=[&](unsigned count){const auto deadline=Clock::now()+std::chrono::seconds(40);while(livePeer.get().size()<count && Clock::now()<deadline){pump(30);std::this_thread::sleep_for(std::chrono::milliseconds(2));}check(livePeer.get().size()==count,"Running firmware sends requested packet count");};
    const auto query=[&](unsigned id,bool bank){u110::Bytes b{0xf0,0x41,std::uint8_t(id),0x23,0x11};for(auto value:{bank?u110::sysexBank:u110::sysexTemporary,bank?0x4000u:256u})for(int shift:{14,7,0})b.push_back(std::uint8_t((value>>shift)&127));unsigned sum=0;for(unsigned i=5;i<b.size();++i)sum+=b[i];b.push_back(std::uint8_t((-sum)&127));b.push_back(0xf7);return b;};
    unsigned device=0;for(;device<16;++device){const auto b=query(device,false);liveBackend->inject(juce::MidiMessage(b.data(),int(b.size())));pump(500);std::this_thread::sleep_for(std::chrono::milliseconds(20));if(!livePeer.get().empty())break;}check(device<16,"Firmware responds only at its configured device ID");waitPackets(2);auto patch=u110::parsePatchFile(combine(livePeer.get()));const auto generation=processor.session.view().memoryGeneration;
    check(processor.producesMidi() && hostReply==combine(livePeer.get()),"Host and direct outputs carry the same firmware SysEx bytes");
    check(processor.nativeSysex.capturedSysex()==hostReply,"Firmware capture matches both live outputs");
    processor.nativeSysex.clearCapture();
    check(!processor.nativeSysex.capturedSize(),"Clear capture removes the previous complete transfer");
    patch.packets[0].data[8]=2;for(const auto& p:patch.packets){auto b=u110::encodeSysex({p});midi.addEvent(juce::MidiMessage(b.data(),int(b.size())),17);block();pump(250);}livePeer.clear();auto request=query(device,false);liveBackend->inject(juce::MidiMessage(request.data(),int(request.size())));waitPackets(2);auto changed=u110::parsePatchFile(combine(livePeer.get()));check(changed.packets[0].data==patch.packets[0].data && changed.packets[1].data==patch.packets[1].data,"Host SysEx edits read back through the same live firmware");check(processor.session.view().memoryGeneration==generation,"Native transfer never replaces the engine with an offline candidate");
    // Edisyn sends a name edit to the direct parameter address 00 01 00.
    // The temporary-patch dump exposes the resulting name as 20 nibbles.
    u110::Bytes name;
    for(unsigned char c:std::string("EdisynTest")) {
        name.push_back(c&15);
        name.push_back(c>>4);
    }
    const auto rename=u110::encodeSysex({{std::uint8_t(device),0x80,name}});
    liveBackend->inject(juce::MidiMessage(rename.data(),int(rename.size())));
    pump(250);
    livePeer.clear();
    liveBackend->inject(juce::MidiMessage(request.data(),int(request.size())));
    waitPackets(2);
    const auto renamed=u110::parsePatchFile(combine(livePeer.get()));
    check(std::equal(name.begin(),name.end(),renamed.packets[0].data.begin()+8),
          "Edisyn-style direct parameter write changes the live patch name");
    const auto& original=changed.packets[0].data;
    const auto undo=u110::encodeSysex({{std::uint8_t(device),0x80,{original.begin()+8,original.begin()+28}}});
    liveBackend->inject(juce::MidiMessage(undo.data(),int(undo.size())));
    pump(250);
    auto corrupt=patch.packets[0];corrupt.data[8]=3;auto bad=u110::encodeSysex({corrupt});bad[bad.size()-2]^=1;liveBackend->inject(juce::MidiMessage(bad.data(),int(bad.size())));pump(250);
    corrupt.device=std::uint8_t((device+1)%16);auto other=u110::encodeSysex({corrupt});liveBackend->inject(juce::MidiMessage(other.data(),int(other.size())));pump(250);livePeer.clear();liveBackend->inject(juce::MidiMessage(request.data(),int(request.size())));waitPackets(2);check(u110::parsePatchFile(combine(livePeer.get())).packets[0].data==patch.packets[0].data,"Original firmware ignores bad checksums and other device IDs");
    corrupt.device=std::uint8_t(device);corrupt.data[8]=2;auto direct=u110::encodeSysex({corrupt});liveBackend->inject(juce::MidiMessage(direct.data(),int(direct.size())));pump(250);
    if(factoryDump) {
        const juce::File file(juce::String::fromUTF8(factoryDump));
        juce::MemoryBlock contents;
        check(file.getSize()>0 && file.getSize()<=65536 && file.loadFileAsData(contents),
              "Load the external U-110 factory bank fixture");
        const auto* bytes=static_cast<const std::uint8_t*>(contents.getData());
        const u110::Bytes fileBytes(bytes,bytes+contents.getSize());
        const auto factory=u110::parsePatchFile(fileBytes);
        check(!factory.temporary && factory.patches==64,"Fixture contains all 64 stored patches");
        const auto panelTap=[&](unsigned bit){processor.session.panelButton(bit,false);block();pump(200);};
        for(auto bit:{1u,3u,5u,3u,3u,5u,5u,4u}) panelTap(bit);
        const auto sendPacket=[&](u110::SysexPacket packet) {
            packet.device=std::uint8_t(device);
            const auto data=u110::encodeSysex({packet});
            liveBackend->inject(juce::MidiMessage(data.data(),int(data.size())));
            pump(170);
        };
        const auto readBank=[&] {
            livePeer.clear();
            const auto rq1=query(device,true);
            liveBackend->inject(juce::MidiMessage(rq1.data(),int(rq1.size())));
            waitPackets(128);
            return u110::parsePatchFile(combine(livePeer.get())).packets;
        };
        auto altered=factory.packets.front();
        altered.data[8]^=1;
        sendPacket(altered);
        const auto changedBank=readBank();
        const auto match=[&](const auto& bank,const auto& expected) {
            return std::any_of(bank.begin(),bank.end(),[&](const auto& packet) {
                return packet.address==expected.address && packet.data==expected.data;
            });
        };
        check(match(changedBank,altered),"Live firmware accepts an altered stored block before restore");
        auto packets=factory.packets;
        for(auto& packet:packets) packet.device=std::uint8_t(device);
        const auto replayBytes=packets.front().device==factory.packets.front().device ? fileBytes : u110::encodeSysex(packets);
        check(!processor.nativeSysex.replayFile({0xf0,0x41}),"File replay rejects incomplete framing");
        const auto deliveredBefore=processor.nativeSysex.filePacketsDelivered();
        const auto activityBefore=processor.midiActivity.snapshot();
        juce::TemporaryFile replayFixture(".syx");
        check(replayFixture.getFile().replaceWithData(replayBytes.data(),replayBytes.size()),"Create addressed bank fixture");
        check(processor.nativeSysex.queueReplayFile(replayFixture.getFile()),"Worker reads and validates the factory file");
        check(processor.nativeSysex.fileReplayActive(),"File reports receiving while packets are pending");
        // Pump emulated time until every file packet reaches the audio consumer.
        const auto deadline=Clock::now()+std::chrono::seconds(40);
        while(processor.nativeSysex.filePacketsDelivered()<deliveredBefore+128 && Clock::now()<deadline) {
            pump(250);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        check(processor.nativeSysex.filePacketsDelivered()==deliveredBefore+128,"All factory file packets reach the live UART path");
        while(processor.nativeSysex.fileReplayActive() && Clock::now()<deadline)pump(25);
        const auto activityAfter=processor.midiActivity.snapshot();
        check(!processor.nativeSysex.fileReplayActive() && activityAfter.all==activityBefore.all+128 && activityAfter.channels==activityBefore.channels,
              "Every replayed packet flashes the global MIDI light and receiving clears after delivery");
        pump(250);
        const auto restoredBank=readBank();
        for(const auto& packet:factory.packets)
            check(match(restoredBank,packet),"Live firmware reads back the exact factory block");
        check(processor.session.view().memoryGeneration==generation,"Factory bank restore uses the same live engine");
        check(!processor.nativeSysex.view().inputError && !processor.nativeSysex.view().outputError,
              "Factory bank completes without port overflow");
        // Stop making processBlock calls. Idle time must use this same engine.
        auto idlePatch=patch.packets.front();
        idlePatch.data[8]^=1;
        // Wait beyond the idle grace interval to exercise waking a parked engine.
        std::this_thread::sleep_for(std::chrono::milliseconds(1700));
        const auto idleBefore=processor.nativeSysex.filePacketsDelivered();
        check(processor.nativeSysex.replayFile(u110::encodeSysex({idlePatch})),
              "Can queue a live file packet before the host goes idle");
        until([&]{return processor.nativeSysex.filePacketsDelivered()>idleBefore;},
              "Idle clock consumes the file with no host callbacks");
        processor.nativeSysex.clearCapture();
        livePeer.clear();
        liveBackend->inject(juce::MidiMessage(request.data(),int(request.size())));
        until([&]{return livePeer.get().size()==2;},"Idle clock replies to direct RQ1 without host callbacks");
        const auto idleReply=combine(livePeer.get());
        check(u110::parsePatchFile(idleReply).packets.front().data==idlePatch.data,
              "Idle file replay is applied by the original live firmware");
        check(processor.nativeSysex.capturedSysex()==idleReply,"Idle reply is also captured");

        hostReply.clear();
        block();
        check(hostReply==idleReply,"First resumed callback emits the idle SysEx reply without a second request");
        block();
        check(hostReply==idleReply,"Idle SysEx frames are delivered to the host once");
        check(processor.session.view().memoryGeneration==generation,"Idle handoff does not replace the live engine");
        livePeer.clear();
        auto fullRequest=query(device,true);
        liveBackend->inject(juce::MidiMessage(fullRequest.data(),int(fullRequest.size())));
        until([&]{return livePeer.get().size()==128;},"Full bank completes while host is parked");
        juce::MidiBuffer emptyDestination;
#if JUCE_MAC
        const auto heapBefore=heapStats();
#endif
        const auto resumedAt=Clock::now();
        processor.processBlock(audio,emptyDestination);
        const auto micros=std::chrono::duration<double,std::micro>(Clock::now()-resumedAt).count();
#if JUCE_MAC
        const auto heapAfter=heapStats();
        std::cout<<"Resume process heap delta: "<<int64_t(heapAfter.blocks_in_use)-int64_t(heapBefore.blocks_in_use)
                 <<" live allocations, "<<int64_t(heapAfter.size_in_use)-int64_t(heapBefore.size_in_use)<<" bytes\n";
#endif
        check(emptyDestination.getNumEvents()==128 && !processor.diagnostics.hostSysExDrops.load() &&
              !processor.diagnostics.bufferGrowths.load(),
              "First callback transfers the full bank to an empty destination");
        u110::Bytes resumedBank;
        for(const auto event:emptyDestination)
            resumedBank.insert(resumedBank.end(),event.data,event.data+event.numBytes);
        check(resumedBank==combine(livePeer.get()),"Resumed bank preserves every firmware byte in FIFO order");
        emptyDestination.clear();
        processor.processBlock(audio,emptyDestination);
        check(emptyDestination.isEmpty(),"No repeated bank on the next callback");
        std::cout<<"128-frame resume, 256 samples at 48 kHz: "<<micros<<" microseconds\n";
        processor.releaseResources();
        std::cout<<"PASS: "<<checks<<" native port checks including 128 matching factory blocks; software endpoints only\n";
        return;
    }
    processor.releaseResources();
    livePeer.clear();
    liveBackend->inject(juce::MidiMessage(request.data(),int(request.size())));
    until([&]{return livePeer.get().size()==2;},"Direct SysEx remains available after the host releases audio");
    check(u110::parsePatchFile(combine(livePeer.get())).packets[0].data==patch.packets[0].data,
          "Idle lifecycle reset preserves the live patch");
    processor.prepareToPlay(48000,256);
    block();
    {std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());}check(processor.nativeSysex.view().inputOpen && processor.nativeSysex.view().outputOpen,"Closing editor retains processor-owned direct ports");
    processor.session.publishNativeState();check(processor.session.requestBoot(false),"Warm boot queues worker restart");check(processor.session.audioGeneration()==0,"Explicit boot immediately mutes old engine");until([&]{return !processor.session.view().busy;},"Warm boot finishes");block();check(processor.session.view().boot->lcd.row(0).find("Bc.Piano")!=std::string::npos,"Warm boot retains latest live temporary edit");check(processor.session.requestBoot(true),"Cold boot queues factory initialization");until([&]{return !processor.session.view().busy;},"Cold boot finishes");block();check(processor.session.view().boot->lcd.row(0).find("P-01:Ac.Piano")==0,"Cold boot ignores stale edited mailbox and restores factory patch");
    const auto waitDump=[&](unsigned expected){const auto deadline=Clock::now()+std::chrono::seconds(40);while(livePeer.get().size()<expected && Clock::now()<deadline){pump(30);std::this_thread::sleep_for(std::chrono::milliseconds(2));}check(livePeer.get().size()==expected,"Native panel dump frame count completes");};
    const auto tap=[&](unsigned bit){processor.session.panelButton(bit,false);block();pump(200);};
    livePeer.clear();for(auto bit:{1u,2u,2u,3u,3u,5u,2u,2u,5u,5u})tap(bit);pump(30000);waitDump(25);
    const auto setup=u110::decodeSysex(combine(livePeer.get()));check(setup.front().address==0x4000 && setup.front().data.size()==32,"Native panel setup dump keeps the firmware's system message");for(unsigned i=1;i<25;++i)check(setup[i].address==0x18000+(i-1)*128 && setup[i].data.size()==128,"Native panel dump preserves all 24 drum-map frames");
    livePeer.clear();tap(3);tap(3);tap(5);pump(30000);waitDump(128);
    const auto dumped=u110::decodeSysex(combine(livePeer.get()));std::array<bool,16384> covered{};for(const auto& p:dumped){check(p.address>=u110::sysexBank && p.address-u110::sysexBank+p.data.size()<=covered.size(),"Stored dump remains in bank address range");for(unsigned i=0;i<p.data.size();++i)covered[p.address-u110::sysexBank+i]=true;}check(std::all_of(covered.begin(),covered.end(),[](bool v){return v;}),"Original panel Bulk Dump sends all stored patches through the live port");
    check(!processor.nativeSysex.view().inputError && !processor.nativeSysex.view().outputError,"Full bank has no receive or transmit overflow");processor.releaseResources();std::cout<<"PASS: "<<checks<<" native port/firmware/boot checks; software endpoints only\n";
}
