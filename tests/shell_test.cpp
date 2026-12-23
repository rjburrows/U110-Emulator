#include "processor_benchmark.h"
#include "fixture_path.h"
#include "PluginProcessor.h"
#include "FrontPanel.h"
#include "sysex.h"
#include "native_engine.h"
#include "PluginEditor.h"
void runLiveMidiTests(const char*,bool);
void runMultiOutputHostTests(const char*);
void runIdleCpuProbe(const char*);
void runNativePortTests(const char*,const char* = nullptr);
void runPartEditingHostTests(const char*,const juce::File&);
#include <chrono>
#include <cmath>
#include <iostream>
#include <future>
#include <thread>
struct ProcessorHandoverTest {
    static void hold(U110Processor& p,std::promise<void>& locked,std::future<void> release) {
        const juce::ScopedLock lock(p.nativeLock);
        locked.set_value();
        release.wait_for(std::chrono::seconds(3));
    }
};
void testDefaultStore();
void testStateCompatibility(const char*);
void testUserDefaults(const char*,const juce::File&);
void testMidiWorkerRecovery();
void testAuDirectInput(LoaderSession::WorkerHooks,const char*,const char*);

namespace {
unsigned checks=0;
// Finish drawing before any pixel reads or PNG encoding on Windows.
juce::Image renderTestFrame(juce::Component& component, int scale = 1) {
    juce::Image frame(juce::Image::RGB, component.getWidth() * scale,
                      component.getHeight() * scale, true, juce::SoftwareImageType{});
    {
        juce::Graphics graphics(frame);
        graphics.addTransform(juce::AffineTransform::scale(static_cast<float>(scale)));
        component.paintEntireComponent(graphics, true);
    }
    return frame;
}

void check(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
LoaderView settled(U110Processor& p) {
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    while (std::chrono::steady_clock::now()<until) {
        auto v=p.session.view();if (!v.busy) return v;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    throw std::runtime_error("Loader worker timeout");
}
void callback(U110Processor& p,bool loaded=false) {
    for (double rate:{44100.,48000.,96000.}) for (int size:{1,64,512,2048}) {
        p.prepareToPlay(rate,size);
        juce::AudioBuffer<float> audio(2,size);juce::MidiBuffer midi;
        for (int c=0;c<2;++c) for (int i=0;i<size;++i) audio.setSample(c,i,0.5f);
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
        p.processBlock(audio,midi);bool heard=audio.getMagnitude(0,size)>.000001f;
        if(loaded)for(int frames=size;frames<int(rate*.025);frames+=size){p.processBlock(audio,midi);heard|=audio.getMagnitude(0,size)>.000001f;}
        check((loaded?heard:audio.getMagnitude(0,size)==0) && audio.getMagnitude(0,size)<1 && midi.isEmpty(),"Native callback renders after UART latency; unloaded output silent; no MIDI echo");p.releaseResources();
    }
}
class WorkerGate {
    std::promise<void> reached,release;
    std::future<void> arrival=reached.get_future(),resume=release.get_future();
    bool opened=false;
public:
    void pause() {
        reached.set_value();
        resume.wait_for(std::chrono::seconds(15));
    }
    bool arrived() {return arrival.wait_for(std::chrono::seconds(5))==std::future_status::ready;}
    void open() {
        if(!opened) {
            opened=true;
            release.set_value();
        }
    }
};
struct OpenGateOnExit {
    WorkerGate& gate;
    ~OpenGateOnExit() {gate.open();}
};

LoaderSession::WorkerHooks syntheticRomHooks() {
    auto roms=std::make_shared<u110::NativeRoms>();
    u110::Bytes firmware(65536,0xfd);
    // Enable the UART and continuously store its most recent byte in battery RAM.
    constexpr std::uint8_t program[]={
        0xb1,9,0x11,0xb1,5,0x0e,0xb1,0x80,0x0e,
        0xb0,7,0x20,0xc7,1,0,0x21,0x20,0x27,0xf6
    };
    std::copy(std::begin(program),std::end(program),firmware.begin()+0x2080);
    roms->firmware=std::make_shared<const u110::Bytes>(std::move(firmware));
    roms->waves=std::make_shared<const u110::Bytes>(0x400000,0);
    roms->decodedWaves=roms->waves;
    return {[roms](const std::string&,const std::string& requested,
                   std::vector<std::string>& versions,std::string& selected) {
        versions={"2.00","2.03"};
        selected=requested.empty()?versions.back():requested;
        return roms;
    },{},{},{}};
}

#include "transport_checks.h"

void firstConfigDuringStartup() {
    WorkerGate gate;
    auto hooks=syntheticRomHooks();
    hooks.readDefault=[&](const std::string&) {
        gate.pause();
        LoaderSession::StartupSound sound;
        sound.memory=std::make_shared<u110::BatteryImage>();
        return sound;
    };
    U110Processor p(nullptr,{},std::move(hooks));
    OpenGateOnExit release{gate};
    p.session.request(fixturePath("fixture"),{}, "2.03",LoaderSession::RomLoad::Default);
    check(gate.arrived(),"Paused first load before opening Config");
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"))->onClick();
    auto* page=editor->findChildWithID("settings.dialog")->findChildWithID("settings.page.0");
    auto verify=[&](const juce::String& state) {
        for(int i=1;i<=4;++i) {
            auto* slot=dynamic_cast<juce::TextButton*>(page->findChildWithID("config.card."+juce::String(i)));
            check(page->isVisible() && slot && slot->isVisible() &&
                  page->getComponentAt(slot->getBounds().getCentre())==slot &&
                  slot->getButtonText().startsWith("Slot "+juce::String(i)), "First Config shows each slot");
            check(slot->isEnabled(),"First Config allows slot navigation");
            check(slot->getButtonText().contains(state),"Slot reflects startup progress");
        }
    };
    auto reopen=[&](const char* state) {
        for(int i=0;i<10;++i) {
            auto* dialog=editor->findChildWithID("settings.dialog");
            check(dialog->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "Config closes");
            dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"))->onClick();
            verify(state);
        }
    };
    verify("Loading");
    reopen("Loading");
    gate.open();
    check(settled(p).loaded,"First load completes with Config open");
    juce::Thread::sleep(250);
    juce::Timer::callPendingTimersSynchronously();
    verify("Empty");
    p.session.request(fixturePath("fixture"),{}, "2.00");
    check(settled(p).loaded,"Firmware change");
    reopen("Empty");
    p.setStateInformation(nullptr,0);
    reopen("Empty");
    juce::MemoryBlock valid;
    u110::encodeProjectState(fixturePath("fixture"),"2.03",.3f,nullptr,valid);
    p.setStateInformation(valid.getData(),int(valid.getSize()));
    check(settled(p).loaded,"Session restoration");
    reopen("Empty");
}

void startupRace() {
    for(bool malformed:{false,true}) {
        WorkerGate gate;
        auto hooks=syntheticRomHooks();
        hooks.readDefault=[&](const std::string&) {
            gate.pause();
            LoaderSession::StartupSound sound;
            sound.memory=std::make_shared<u110::BatteryImage>();
            sound.gain=.21f;
            return sound;
        };
        U110Processor p(nullptr,{},std::move(hooks));
        OpenGateOnExit release{gate};
        p.session.request(fixturePath("fixture"),{}, "2.03",LoaderSession::RomLoad::Default);
        check(gate.arrived(),"Startup stopped during default read");
        juce::MemoryBlock host;
        u110::encodeProjectState(fixturePath("fixture"),"2.00",.61f,nullptr,host);
        if(malformed)host.setSize(9);
        p.setStateInformation(host.getData(),int(host.getSize()));
        gate.open();
        const auto view=settled(p);
        if(malformed) {
            juce::MemoryBlock saved;
            p.getStateInformation(saved);
            check(!view.loaded && view.failure==LoaderFailure::Restore && host==saved,"Rejected host data survives default cancellation");
        } else check(view.loaded && view.firmwareVersion=="2.00" &&
                   p.session.projectSave(p.masterGain).gain==.61f,"Host wins over a late startup default");
    }
}

void handoverAndRecovery() {
    auto hooks=syntheticRomHooks();
    const auto original=hooks.loadRoms;
    hooks.loadRoms=[original](const auto& path,const auto& version,auto& choices,auto& selected) {
        if(path==fixturePath("throw")) throw 42;
        return original(path,version,choices,selected);
    };
    U110Processor processor(nullptr,{},std::move(hooks));
    check(processor.session.request(fixturePath("fixture")) && settled(processor).loaded,"Handover fixture loaded");
    processor.prepareToPlay(48000,512);
    juce::AudioBuffer<float> block(2,512);
    juce::MidiBuffer midi;
    processor.processBlock(block,midi);
    std::promise<void> locked,release;
    auto worker=std::async(std::launch::async,[&]{
        ProcessorHandoverTest::hold(processor,locked,release.get_future());
    });
    locked.get_future().wait();
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(115)),0);
    block.setSample(0,0,1.f);
    processor.processBlock(block,midi);
    release.set_value();
    worker.get();
    check(processor.diagnostics.deferredBlocks==1 && midi.isEmpty() && block.getMagnitude(0,512)==0,
          "Busy renderer returns silence without waiting or echoing MIDI");
    processor.processBlock(block,midi);
    LoaderSession::MemoryState live;
    check(processor.session.nativeMemoryState(live) && live.memory.backup[0x100]==115,
          "Deferred note reached synthetic firmware");
    // Two maximum host blocks take 512 ms here, longer than the normal
    // inactivity threshold. MIDI at the very end still needs idle UART time.
    processor.prepareToPlay(8000,2048);
    block.setSize(2,2048);
    midi.addEvent(juce::MidiMessage::noteOn(1,61,juce::uint8(113)),2047);
    processor.processBlock(block,midi);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(std::chrono::steady_clock::now()<deadline) {
        if(processor.session.nativeMemoryState(live) && live.memory.backup[0x100]==113) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(live.memory.backup[0x100]==113,"Idle service completes the last large-block event");
    check(processor.session.request(fixturePath("throw")),"Unexpected loader exception scheduled");
    const auto failed=settled(processor);
    check(failed.loaded && failed.failure!=LoaderFailure::None,"Loader exception retains the engine");
    check(processor.session.request(fixturePath("retry")) && settled(processor).failure==LoaderFailure::None,
          "Loader accepts new work after exception");
}

void recoveryAdvice() {
    LoaderSession session(nullptr,[](const std::string&,bool) {
        return []() -> bool { throw std::runtime_error("Cannot persist configuration"); };
    },syntheticRomHooks());
    const auto wait=[&] {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(session.view().busy && std::chrono::steady_clock::now()<end)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(!session.view().busy && session.view().loaded,"Recovery fixture remains loaded");
        check(session.hasReplacement(), "Replacement remains serviceable after fault");
        session.beginAudioBlock();
        check(session.acceptsIdleInput(session.audioGeneration()), "Replacement accepts idle work");
    };
    session.panelButton(1,true);
    check(session.hasPanelWork() && !session.acceptsIdleInput(0), "Queued input cannot wake missing firmware");
    session.request(fixturePath("fixture"),{}, {},LoaderSession::RomLoad::Config);
    wait();
    check(session.view().failure==LoaderFailure::SaveConfiguration,
          "Throwing configuration commit preserves a usable engine");
    const auto overload=[&] {
        const std::uint8_t msg[]={0xb0,7,100};
        for(int i=0;i<3000;++i) session.midiAudio(msg,3);
        float l[16],r[16];
        session.renderAudio(l,r,16,48000,.75f);
        check(session.audioFault()==int(u110::AudioFault::MidiQueue),"Queue overload is classified");
        session.panelButton(1,true);
        check(session.hasPanelWork() && !session.acceptsIdleInput(session.audioGeneration()),
              "Held panel input cannot extend a faulted engine's tail");
    };
    overload();
    check(!session.warmRecoveryAttempted() && session.requestBoot(false),"First fault offers warm recovery");
    wait();
    overload();
    check(session.warmRecoveryAttempted(),"Recurring fault records unsuccessful recovery");
    check(session.requestBoot(true),"Explicit cold boot is available");
    wait();
    check(!session.audioFault() && !session.warmRecoveryAttempted(),"Cold boot resets recovery advice");
}

void hostResumesDuringIdleReset() {
    WorkerGate gate;
    auto hooks=syntheticRomHooks();
    hooks.beforeIdleResetPublish=[&]{gate.pause();};
    U110Processor processor(nullptr,{},std::move(hooks));
    OpenGateOnExit cleanup{gate};
    check(processor.session.request(fixturePath("synthetic-u110")) && settled(processor).loaded,
          "Synthetic firmware is ready for the idle reset race");
    processor.prepareToPlay(48000,512);
    juce::AudioBuffer<float> audio(2,512);
    juce::MidiBuffer midi;
    processor.processBlock(audio,midi);
    processor.releaseResources();
    processor.session.panelButton(0,false);
    check(gate.arrived(),"Idle reset is paused immediately before publishing its candidate");

    constexpr juce::uint8 velocity=117;
    auto host=std::async(std::launch::async,[&]{
        midi.addEvent(juce::MidiMessage::noteOn(1,60,velocity),0);
        processor.processBlock(audio,midi);
    });
    const bool returnedWhilePaused=host.wait_for(std::chrono::seconds(5))==std::future_status::ready;
    gate.open();
    host.get();
    check(returnedWhilePaused,"Host callback completes while the idle reset worker is paused");
    // This failing card request changes no audio state and completes after the
    // stale candidate has crossed the publication point.
    check(processor.session.requestCard(0,fixturePath("synthetic-u110/missing.rom")) &&
          settled(processor).cardChange.failed(),"Loader worker passed the idle reset publication point");
    processor.processBlock(audio,midi);
    LoaderSession::MemoryState live;
    check(!processor.session.audioFault() && processor.session.nativeMemoryState(live) &&
          live.memory.backup[0x100]==velocity,
          "The stale idle candidate cannot erase the resumed host note received by the firmware");
}

void overlappingProjectRestores() {
    for(bool includeRam:{false,true}) {
        WorkerGate gate;
        unsigned staged=0,committed=0;
        LoaderSession session(nullptr,[&](const std::string&,bool) {
            if(++staged==1)gate.pause();
            return [&]{++committed;return true;};
        },syntheticRomHooks());
        OpenGateOnExit cleanup{gate};
        auto memoryA=std::make_shared<u110::BatteryImage>();
        memoryA->backup[0x170]=0xa1;
        auto memoryB=std::make_shared<u110::BatteryImage>();
        memoryB->backup[0x170]=0xb2;
        u110::PcmCardSlots cardsA,cardsB;
        cardsA[0]={fixturePath("synthetic-u110/a.rom"),std::string(64,'a'),8,false};
        cardsB[3]={fixturePath("synthetic-u110/b.rom"),std::string(64,'b'),9,false};
        std::atomic<float> volume{.75f};
        const auto waitForLoader=[&] {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            while(session.view().busy && std::chrono::steady_clock::now()<deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            const auto view=session.view();
            return !view.busy && view.loaded;
        };
        auto currentMemory=std::make_shared<u110::BatteryImage>();
        currentMemory->backup[0x170]=0xc3;
        check(session.request(fixturePath("synthetic-u110/current"),currentMemory) && waitForLoader(),
              "A distinct patch bank is committed before either restore");
        session.beginAudioBlock(&volume);
        session.publishNativeState();
        check(session.request(fixturePath("synthetic-u110/A"),memoryA,"2.00",LoaderSession::RomLoad::Restore,
                              RestoreOrigin{},cardsA,.22f) && gate.arrived(),
              "Restore A is paused after preparing a candidate");
        check(session.request(fixturePath("synthetic-u110/B"),includeRam?memoryB:nullptr,"2.03",
                              LoaderSession::RomLoad::Restore,RestoreOrigin{},cardsB,.61f),
              "Restore B supersedes the staged candidate A");
        const auto matchesB=[&](const LoaderSession::ProjectSave& saved) {
            return saved.folder==fixturePath("synthetic-u110/B") && saved.firmware=="2.03" &&
                   saved.gain==.61f && saved.cards==cardsB;
        };
        const auto pending=session.projectSave(volume);
        check(matchesB(pending) && pending.memory==(includeRam?memoryB:nullptr),
              "Autosave during overlap uses only B fields and preserves absent or supplied patch RAM");
        gate.open();
        check(waitForLoader() && committed==1,
              "Only the latest restore commits its candidate and configuration");
        const auto after=session.projectSave(volume);
        check(matchesB(after) && after.memory && after.memory->backup[0x170]==(includeRam?0xb2:0),
              "Committed state contains B RAM or fresh data after B omitted RAM");
        check(volume.load()==.75f,"The pending audio handoff preserves the outgoing volume");
        session.beginAudioBlock(&volume);
        check(volume.load()==.61f,"Only B gain reaches the audio engine");
    }
}

void saveDuringRestore(const std::string& directory) {
    std::atomic<bool> staged{false},resume{false};
    LoaderSession session(nullptr,[&](const std::string&,bool) {
        staged.store(true);
        while(!resume.load())std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return []{return true;};
    });
    struct ResumeOnExit {
        std::atomic<bool>& resume;
        ~ResumeOnExit() {resume.store(true);}
    } release{resume};
    const auto waitFor=[&](auto ready) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
        while(!ready() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return ready();
    };
    std::atomic<float> gain{.75f};
    check(session.request(directory) && waitFor([&]{return !session.view().busy;}) &&
          session.projectSave(gain).memory,"Loaded session has committed patch RAM");
    check(session.request(directory+"/",{}, {},LoaderSession::RomLoad::Restore,RestoreOrigin{}, {},.31f) &&
          waitFor([&]{return staged.load();}),"Restore without RAM is paused before commit");
    const auto pending=session.projectSave(gain);
    check(pending.folder==directory+"/" && pending.gain==.31f && !pending.memory,
          "Saving during restore preserves the incoming project's explicit absence of patch RAM");
    resume.store(true);
    check(waitFor([&]{return !session.view().busy;}) && session.projectSave(gain).gain==.31f,
          "Saving after commit retains the restored trim before the audio handoff");
    session.beginAudioBlock(&gain);
    check(gain.load()==.31f,"Restored trim and engine reach audio together");
}
void romPersistence(const std::string& directory) {
    saveDuringRestore(directory);
    juce::TemporaryFile config(".xml");
    const auto makeStandalone=[&] {
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
        auto processor=std::make_unique<U110Processor>(nullptr,config.getFile());
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        return processor;
    };
    U110Processor configured(nullptr,config.getFile());
    check(configured.session.request(directory,{},{},LoaderSession::RomLoad::Config) &&
          settled(configured).loaded && config.getFile().existsAsFile(),"Validated Config choice saves the default ROM folder");
    const auto originalConfig=config.getFile().loadFileAsString();
    configured.session.request(config.getFile().getFullPathName().toStdString(),{},{},LoaderSession::RomLoad::Config);
    check(settled(configured).message.find("ROM load failed:")!=std::string::npos &&
          config.getFile().loadFileAsString()==originalConfig,"Invalid Config choice preserves a valid default folder");

    juce::MemoryBlock lastState;
    {
        auto standalone=makeStandalone();
        check(standalone->wrapperType==juce::AudioProcessor::wrapperType_Standalone &&
              settled(*standalone).loaded,"Fresh standalone uses the configured folder");
        standalone->prepareToPlay(48000,512);
        juce::AudioBuffer<float> audio(2,512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::programChange(16,1),0);
        standalone->processBlock(audio,midi);
        for(unsigned i=0;i<24;++i) standalone->processBlock(audio,midi);
        standalone->masterGain.store(.42f);
        LoaderSession::PanelState panel;
        check(standalone->session.nativePanel(panel) && panel.panel.lcd.row(0).find("P-02:")==0,
              "Standalone fixture selects a different live patch");
        standalone->getStateInformation(lastState);
    }
    const auto xml=juce::AudioProcessor::getXmlFromBinary(lastState.getData(),int(lastState.getSize()));
    check(xml && xml->getStringAttribute("schema")=="6","Standalone writes a timestamped state");
    const auto savedAt=xml->getStringAttribute("savedAtMs").getLargeIntValue();
    check(savedAt>0 && savedAt<=juce::Time::currentTimeMillis(),"Standalone state contains the actual save time");

    U110Processor freshPlugin(nullptr,config.getFile());
    const auto fresh=settled(freshPlugin);
    check(fresh.loaded && fresh.activeDirectory==directory && fresh.boot->lcd.row(0).find("P-01:")==0 &&
          freshPlugin.masterGain.load()==.75f && !fresh.previousState,
          "Fresh DAW instance shares only the ROM location and boots to factory state");

    auto relaunched=makeStandalone();
    relaunched->setStateInformation(lastState.getData(),int(lastState.getSize()));
    const auto resumed=settled(*relaunched);
    juce::AudioBuffer<float> restoreAudio(2,128);
    juce::MidiBuffer restoreMidi;
    relaunched->processBlock(restoreAudio,restoreMidi);
    check(resumed.loaded && resumed.boot->lcd.row(0).find("P-02:")==0 &&
          resumed.previousState && resumed.previousState->savedAtMs==savedAt && relaunched->masterGain.load()==.42f,
          "Standalone relaunch restores patch, volume and prior state timestamp");
    const auto frontStatus=[](U110Processor& processor) {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* status=dynamic_cast<juce::Label*>(editor->findChildWithID("panel.status"));
        check(status!=nullptr,"Front panel exposes its state status");
        return status->getText();
    };
    const juce::String ready="U110 Ready | Firmware and sound ROMs Running";
    const auto expectedDate=juce::Time(savedAt).formatted("%d %b %Y %H:%M:%S");
    check(frontStatus(*relaunched)==ready+" | Loaded Previous state from "+expectedDate,
          "Standalone auto-recall shows ready status followed by the saved date");

    juce::TemporaryFile namedState("U-110 Live Set & Sounds.filter");
    check(namedState.getFile().replaceWithData(lastState.getData(),lastState.getSize()),"Write a named standalone state file");
    relaunched->loadStateFile(namedState.getFile());
    check(settled(*relaunched).loaded &&
          frontStatus(*relaunched)==ready+" | Loaded Previous state from "+namedState.getFile().getFileName(),
          "Explicit standalone load displays the basename as its restore source");
    check(relaunched->session.requestBoot(false) && settled(*relaunched).loaded &&
          frontStatus(*relaunched)==ready+" | Initialised Memory","Successful reset clears the restore notice");

    xml->setAttribute("romFolder",juce::String::fromUTF8((directory+"/").c_str()));
    xml->setAttribute("schema","5");
    xml->removeAttribute("savedAtMs");
    juce::MemoryBlock differentProject;
    juce::AudioProcessor::copyXmlToBinary(*xml,differentProject);
    freshPlugin.setStateInformation(differentProject.getData(),int(differentProject.getSize()));
    const auto project=settled(freshPlugin);
    check(project.loaded && project.activeDirectory==directory+"/" && project.boot->lcd.row(0).find("P-02:")==0 &&
          project.previousState && project.previousState->savedAtMs==0 &&
          frontStatus(freshPlugin)==ready+" | Loaded Previous state" &&
          config.getFile().loadFileAsString()==originalConfig,
          "DAW project recall wins over defaults and cannot replace an existing shared folder");
    freshPlugin.processBlock(restoreAudio,restoreMidi);
    check(freshPlugin.masterGain.load()==.42f,"DAW restore publishes gain with the prepared engine");
    xml->setAttribute("romFolder",config.getFile().getFullPathName());
    xml->setAttribute("volume",.18);
    juce::MemoryBlock unavailableProject;
    juce::AudioProcessor::copyXmlToBinary(*xml,unavailableProject);
    freshPlugin.setStateInformation(unavailableProject.getData(),int(unavailableProject.getSize()));
    check(settled(freshPlugin).loaded && frontStatus(freshPlugin).startsWith("State restore failed:"),
          "A failed restore shows its error even when previous audio remains available");
    freshPlugin.processBlock(restoreAudio,restoreMidi);
    check(freshPlugin.masterGain.load()==.42f,"A failed restore preserves the active engine's gain");
    freshPlugin.setStateInformation(unavailableProject.getData(),int(unavailableProject.getSize()));
    freshPlugin.setStateInformation(differentProject.getData(),int(differentProject.getSize()));
    check(settled(freshPlugin).loaded,"The latest restore wins");
    freshPlugin.processBlock(restoreAudio,restoreMidi);
    check(freshPlugin.masterGain.load()==.42f,"A superseded restore cannot change the active gain");
    freshPlugin.session.request(config.getFile().getFullPathName().toStdString());
    check(settled(freshPlugin).loaded && frontStatus(freshPlugin).startsWith("ROM load failed:") &&
          frontStatus(freshPlugin).contains("Current sounds remain playable"),
          "A failed ROM load and the retained engine both appear on the front panel");
}
void pcmCardConfiguration(const char* directory,const char* card08,const char* card09,const juce::File& preview) {
    juce::TemporaryFile config(".xml"),cardFile(".ROM");
    const auto path=cardFile.getFile().getFullPathName().toStdString();
    check(juce::File(juce::String(card08)).copyFileTo(cardFile.getFile()),"Prepare a renamed uppercase .ROM fixture");
    U110Processor source(nullptr,config.getFile());
    check(source.session.request(directory,{},{},LoaderSession::RomLoad::Config) && settled(source).loaded,
          "Card fixture has a validated default base ROM folder");
    source.prepareToPlay(48000,256);
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    const auto render=[&](unsigned blocks) {
        float peak=0;
        while(blocks--) {
            source.processBlock(audio,midi);
            peak=std::max(peak,audio.getMagnitude(0,audio.getNumSamples()));
        }
        check(source.session.audioFault()==0,"Card edit keeps processor playback healthy");
        return peak;
    };
    midi.addEvent(juce::MidiMessage::programChange(16,1),0);
    render(40);
    const auto initial=settled(source);
    const auto library = juce::SystemStats::getEnvironmentVariable("U110_TEST_CARD_DIR", "");
    if (library.isNotEmpty()) {
        const auto file = [&](const char* name) {
            return juce::File(library).getChildFile(name).getFullPathName().toStdString();
        };
        const auto organ = file("sn-u110-01.bin"), spla = file("sn-spla-01.bin");
        for (bool reverse : {false, true}) {
            check(source.session.requestCard(3, reverse ? spla : organ) != 0, "Mount media 01");
            const auto before = settled(source);
            check(before.cards[3].mounted, "First card mounted");
            render(10);
            check(source.session.requestCard(0, reverse ? organ : spla) != 0, "Attempt conflicting card");
            const auto after = settled(source);
            const auto result = source.session.editorStatus(false).cardChange;
            check(after.cards == before.cards && result.status == CardChangeResult::Status::Duplicate &&
                  result.occupiedSlot == 3 && result.detail.find("Tone Media 01") != std::string::npos,
                  "Media 01 collision preserves existing card in either order");
            check(source.session.requestCard(3, {}) && !settled(source).cards[3].mounted, "Remove media 01");
            render(10);
        }
    }
    check(source.session.requestCard(1,path),"Insert card 08 into slot 2");
    auto view=settled(source);
    render(40);
    LoaderSession::PanelState live;
    check(view.cards[1].mounted && view.cards[1].number==8 && view.boot==initial.boot &&
          source.session.nativePanel(live) && live.panel.lcd.row(0).find("P-02:")==0,
          "Card insertion preserves the live patch and does not reboot firmware");
    check(source.session.requestCard(2,card09),"Insert card 09 into slot 3");
    view=settled(source);
    check(view.cards[1].mounted && view.cards[2].mounted && view.cards[2].number==9,
          "Two cards coexist in separate physical sockets");
    const auto duplicateTicket=source.session.requestCard(0,card08);
    check(duplicateTicket!=0,"Test a duplicate under a different filename");
    const auto duplicate=settled(source);
    const auto duplicateResult=source.session.editorStatus(false).cardChange;
    check(duplicateResult.ticket==duplicateTicket &&
          duplicateResult.status==CardChangeResult::Status::Duplicate &&
          duplicateResult.occupiedSlot==1 &&
          duplicateResult.detail.find("already assigned to slot 2")!=std::string::npos &&
          duplicate.cards==view.cards && duplicate.memoryGeneration==view.memoryGeneration,
          "Duplicate card contents are rejected with the existing slot number");

    std::unique_ptr<juce::AudioProcessorEditor> editor(source.createEditor());
    auto* full=editor->findChildWithID("frontPanel")->findChildWithID("panel.card.upperRight");
    auto* empty=editor->findChildWithID("frontPanel")->findChildWithID("panel.card.upperLeft");
    check(full && empty && full->getName().contains("SN-U110-08 Synthesizer") && empty->getName().contains("Empty"),
          "Front-panel slots show the mounted library and empty state");
    const auto cardPixel=[](juce::Component& slot) {
        return renderTestFrame(slot).getPixelAt(8, 8);
    };
    check(cardPixel(*full)!=cardPixel(*empty),"An inserted card visibly fills its front-panel slot");
    auto* configButton=dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"));
    configButton->onClick();
    auto* slot2=dynamic_cast<juce::TextButton*>(editor->findChildWithID("settings.dialog")->findChildWithID("settings.page.0")->findChildWithID("config.card.2"));
    check(slot2 && slot2->isVisible() && slot2->getButtonText().contains("SN-U110-08 Synthesizer"),
          "Config shows the same mounted card as the front-panel slot");
    if(preview!=juce::File{}) {
        auto image = renderTestFrame(*editor);
        auto stream=preview.createOutputStream();
        check(stream && stream->setPosition(0) && stream->truncate().wasOk() &&
              juce::PNGImageFormat().writeImageToStream(image,*stream),"Captured Config with both cards");
    }
    dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"))->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
    midi.addEvent(juce::MidiMessage::programChange(16,0),0);
    render(40);
    const auto tap=[&](const char* id,unsigned repeat=1) {
        auto* button=dynamic_cast<juce::TextButton*>(editor->findChildWithID("frontPanel")->findChildWithID(juce::String("panel.")+id));
        check(button && button->isEnabled(),"Native panel button is available");
        for(unsigned i=0;i<repeat;++i) {
            button->setState(juce::Button::buttonDown);
            render(10);
            button->setState(juce::Button::buttonNormal);
            render(28);
        }
    };
    tap("edit");tap("cursorLeft",2);tap("cursorRight");tap("inc");
    tap("cursorLeft",2);tap("cursorRight");tap("inc");tap("cursorLeft",3);tap("inc");
    tap("inc",8);tap("cursorRight");tap("dec");
    check(source.session.nativePanel(live) && live.panel.lcd.row(1).find("FANTASIA")!=std::string::npos,
          "The normal part editor selects the card tone through original firmware");
    const auto partPage=live.panel.lcd.row(0);
    check(source.session.requestCard(1,{}) && settled(source).cards[1].path.empty(),
          "Remove the selected card while on the part editor page");
    render(120);
    check(source.session.nativePanel(live) && live.panel.lcd.row(0)==partPage &&
          live.panel.lcd.row(1).find("No Card!")!=std::string::npos,
          "Removal stays on the edit page and native firmware reports the card absent");
    check(source.session.requestCard(1,path) && settled(source).cards[1].mounted,
          "Reinsert the same card into the empty socket");
    render(120);
    check(source.session.nativePanel(live) && live.panel.lcd.row(0)==partPage &&
          live.panel.lcd.row(1).find("FANTASIA")!=std::string::npos,
          "Insertion keeps the live edit page and the original firmware reads the tone again");
    for(unsigned n=0;n<8;++n) {
        check(source.session.nativePanel(live),"Read original firmware panel while leaving edit mode");
        const auto title=live.panel.lcd.row(0);
        if(title.find("TEMP:")==0 || title.find("P-")==0)break;
        tap("edit");
    }
    check(!live.panel.leds.editOn(),"Return to the firmware playback screen");
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
    check(render(44)>.01f,"Card tone sounds through the normal processor output");
    midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
    for(unsigned n=0;n<600 && render(19)>0;++n) {}
    check(render(20)==0,"The original firmware releases the card tone");
    editor.reset();

    const auto generation=settled(source).memoryGeneration;
    juce::TemporaryFile invalid(".bin");
    check(invalid.getFile().replaceWithText("not a card") && source.session.requestCard(1,invalid.getFile().getFullPathName().toStdString()),
          "Queue an invalid replacement image");
    view=settled(source);
    check(view.cards[1].mounted && view.cards[1].path==path && view.memoryGeneration==generation &&
          source.session.editorStatus(false).cardChange.status==CardChangeResult::Status::InvalidImage,
          "An invalid replacement reports its type and preserves the card and active engine");
    for (const auto size : {524288u, 524289u}) {
        const juce::MemoryBlock bogus(size, true);
        check(invalid.getFile().replaceWithData(bogus.getData(), bogus.getSize()) &&
                  source.session.requestCard(1, invalid.getFile().getFullPathName().toStdString()),
              "Queue an unknown or oversized card");
        view = settled(source);
        check(view.cards[1].mounted && view.cards[1].path == path && view.memoryGeneration == generation &&
                  source.session.editorStatus(false).cardChange.status == CardChangeResult::Status::InvalidImage,
              "Unknown or oversized card preserves the active slot");
    }
    check(source.session.requestBoot(false) && settled(source).boot->cardSense.presentSlots==6,
          "Normal warm boot keeps both cards mounted");

    juce::MemoryBlock project;
    source.getStateInformation(project);
    const auto xml=juce::AudioProcessor::getXmlFromBinary(project.getData(),int(project.getSize()));
    check(xml && xml->getStringAttribute("schema")=="7" && xml->getNumChildElements()==2 && project.getSize()<65536,
          "Saved project stores slot references without embedding ROM images");
    U110Processor restored(nullptr,config.getFile());
    check(settled(restored).boot->cardSense.presentSlots==0,"Fresh instances share the ROM folder and start with empty card slots");
    restored.setStateInformation(project.getData(),int(project.getSize()));
    view=settled(restored);
    check(view.boot->cardSense.presentSlots==6 && view.cards==source.session.cardSlots(),
          "DAW state restores both assigned slots and external paths");
    auto oldState=std::make_unique<juce::XmlElement>(*xml->getChildByName("PcmCard"));
    oldState->setAttribute("slot",4);
    xml->addChildElement(oldState.release());
    juce::MemoryBlock legacyDuplicate;
    juce::AudioProcessor::copyXmlToBinary(*xml,legacyDuplicate);
    restored.setStateInformation(legacyDuplicate.getData(),int(legacyDuplicate.getSize()));
    view=settled(restored);
    check(view.boot->cardSense.presentSlots==6 && view.cards[3].path.empty(),
          "Older projects with duplicate references keep only the first slot");
    check(restored.session.requestCard(1,{}) && settled(restored).cards[2].mounted &&
          restored.session.cardSlots()[1].path.empty(),"Removing one card retains the other");

    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
    U110Processor standalone(nullptr,config.getFile());
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    standalone.setStateInformation(project.getData(),int(project.getSize()));
    check(settled(standalone).boot->cardSense.presentSlots==6,"Standalone restores the same slot references");
    juce::MemoryBlock lastState;
    standalone.getStateInformation(lastState);
    const auto standaloneXml=juce::AudioProcessor::getXmlFromBinary(lastState.getData(),int(lastState.getSize()));
    check(standaloneXml && standaloneXml->getStringAttribute("savedAtMs").getLargeIntValue()>0 &&
          standaloneXml->getNumChildElements()==2,"Standalone preserves card references in timestamped last state");

    check(cardFile.getFile().deleteFile(),"Remove the temporary fixture to test unavailable saved paths");
    U110Processor missing(nullptr,config.getFile());
    missing.setStateInformation(lastState.getData(),int(lastState.getSize()));
    view=settled(missing);
    check(view.loaded && view.boot->cardSense.presentSlots==4 && !view.cards[1].mounted &&
          view.cards[1].number==8 && view.cards[1].path==path,"A missing card keeps its slot reference and remaining cards working");
    const auto fingerprint = view.cards[1].sha256;
    check(missing.session.requestCard(1,card09,fingerprint) && settled(missing).cardChange.failed() &&
          missing.session.cardSlots()[1].path == path, "Relinking rejects the wrong image without losing the reference");
    check(missing.session.requestCard(1,card08,fingerprint) && settled(missing).cards[1].mounted,
          "Choosing the original file restores the unavailable card");
}
// A worker may be finishing an idle render after the restart.
// Count rendered blocks only. Deferred MIDI must play without resending.
void renderAfterPanic(U110Processor& processor, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const auto before = processor.diagnostics.deferredBlocks.load();
        processor.processBlock(buffer, midi);
        if (processor.diagnostics.deferredBlocks.load() == before)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(false, "Host could not resume rendering after Panic");
}
void panicStress(const char* folder) {
    U110Processor p;
    p.session.request(folder);
    check(settled(p).loaded, "Panic stress boot");
    p.prepareToPlay(48000, 256);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, 256);
    renderAfterPanic(p, audio, midi);
    for (int cycle = 0; cycle < 10; ++cycle) {
        const auto before = p.session.view().completed;
        p.session.requestPanic();
        renderAfterPanic(p, audio, midi);
        check(audio.getMagnitude(0, 256) == 0, "Panic must silence audio");
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (p.session.view().completed == before && std::chrono::steady_clock::now() < limit)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(p.session.view().completed > before && settled(p).loaded, "Panic restart");
        std::this_thread::sleep_for(std::chrono::milliseconds(260));
        if (cycle % 2)
            p.requestAudition();
        else
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
        for (int i = 0; i < 16; ++i)
            renderAfterPanic(p, audio, midi);
        check(audio.getMagnitude(0, 256) > 0.0001f && !p.session.audioFault(), "Post-Panic sound");
    }
    std::cout << "PASS: 10 suspended Panic cycles, deferred blocks " << p.diagnostics.deferredBlocks.load() << std::endl;
}
void audible(U110Processor& p,const juce::File& wav={}) {
    p.prepareToPlay(48000,256);
    juce::AudioBuffer<float> song(2,240000);song.clear();
    struct Event {int tick,note,velocity;};
    const Event events[]={{0,60,100},{18000,60,0},{48000,64,100},{66000,64,0},{96000,67,100},{114000,67,0},{144000,60,100},{144000,64,100},{144000,67,100},{180000,60,0},{180000,64,0},{180000,67,0}};
    for(int start=0;start<song.getNumSamples();start+=256) {
        const int count=std::min(256,song.getNumSamples()-start);
        float* channels[]={song.getWritePointer(0)+start,song.getWritePointer(1)+start};juce::AudioBuffer<float> block(channels,2,count);juce::MidiBuffer midi;
        for(const auto& e:events) if(e.tick>=start && e.tick<start+count) midi.addEvent(e.velocity?juce::MidiMessage::noteOn(1,e.note,juce::uint8(e.velocity)):juce::MidiMessage::noteOff(1,e.note),e.tick-start);
        p.processBlock(block,midi);check(midi.isEmpty(),"Actual processor consumes MIDI without echo");
    }
    check(song.getMagnitude(0,240000)>0.02f && song.getMagnitude(0,240000)<1.f,"Actual processor renders audible bounded ROM piano");
    check(song.getMagnitude(228000,12000)==0,"Actual processor note-off reaches exact silence");
    if(wav!=juce::File{}) {
        check(!wav.existsAsFile() && wav.hasFileExtension("wav"),"New WAV destination only");
        auto stream=wav.createOutputStream();check(bool(stream),"WAV output stream");juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.release(),48000,2,16,{},0));
        check(writer && writer->writeFromAudioSampleBuffer(song,0,song.getNumSamples()),"Saved audio rendered by the actual host processor");
    }
    const auto completed=p.session.view().completed;p.session.requestPanic();juce::AudioBuffer<float> tail(2,256);juce::MidiBuffer midi;p.processBlock(tail,midi);check(tail.getMagnitude(0,256)==0,"Panic clears actual processor output");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    while(p.session.view().completed==completed && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    check(p.session.view().completed>completed && settled(p).loaded,"Native Panic rebuild completes before audition");
    const auto beforeAudition=p.midiActivity.snapshot();
    p.requestAudition();
    for (unsigned i = 0; i < 13; ++i)
        renderAfterPanic(p, tail, midi);
    check(tail.getMagnitude(0,256)>.0001f,"Audition plays through native UART without an external keyboard");
    const auto beforeRepeat=p.midiActivity.snapshot();
    check(beforeRepeat.all==beforeAudition.all+1,"Audition flashes MIDI MESSAGE");
    p.requestAudition();
    for(int i=0;i<8;++i)p.processBlock(tail,midi);
    const auto afterRepeat=p.midiActivity.snapshot();
    check(afterRepeat.all==beforeRepeat.all+1 && afterRepeat.channels==beforeRepeat.channels,"Repeated Audition flashes the global MIDI indicator only");
    for(int i=0;i<300;++i)p.processBlock(tail,midi);check(tail.getMagnitude(0,256)==0,"Repeated Audition automatically releases");
    check(p.midiActivity.snapshot().all==afterRepeat.all+1,"Audition release flashes MIDI MESSAGE");
    p.releaseResources();
}
void picture(U110Processor& p,const juce::File& file={},const juce::File& rackFile={}) {
    const auto before=p.session.view();
    {std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        check(editor && editor->getHeight()==U110Editor::closedHeight,"Compact editor opens at its approved size");
        auto* settings=dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"));
        check(settings && !settings->isVisible() && settings->page(0).findChildWithID("rom.choose") && settings->page(0).findChildWithID("power.cold") && settings->page(0).findChildWithID("power.warm"),"ROM and D20 power controls live inside Config");
        unsigned external=0;for(int i=0;i<editor->getNumChildComponents();++i)if(dynamic_cast<juce::TextButton*>(editor->getChildComponent(i)))++external;
        check(external==4,"Only Config, SysEx, Audition and Tools sit outside the faceplate");
        for(unsigned page=0;page<3;++page){auto* menu=dynamic_cast<juce::TextButton*>(editor->findChildWithID(page==0?"menu.config":page==1?"menu.sysex":"menu.tools"));check(menu!=nullptr,"D20 header menu exists");menu->onClick();check(settings->isVisible() && settings->selectedPage()==page && editor->getHeight()==U110Editor::settingsHeight,"Menu opens the matching instance-owned page");check(settings->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && !settings->isVisible() && editor->getHeight()==U110Editor::closedHeight,"Escape closes and restores compact editor");}
        check(!editor->findChildWithID("engine.native"),"Native-only editor has no engine selector");
        for(const auto* id:{"sysex.loadFile","sysex.saveCapture","sysex.clearCapture"})
            check(settings->page(1).findChildWithID(id)!=nullptr,"Native SysEx file controls are present");
        for(const auto* id:{"sysex.import","sysex.exportPatch","sysex.exportBank","rom.reload","audio.panic"})check(!editor->findChildWithID(id),"Removed utility controls are absent");
        auto* panel=dynamic_cast<U110FrontPanel*>(editor->findChildWithID("frontPanel"));
        check(panel!=nullptr,"Hardware front panel exists separately from ROM utilities");
        unsigned caps=0,slots=0;
        for(int i=0;i<panel->getNumChildComponents();++i) {
            auto* component=panel->getChildComponent(i);
            if(dynamic_cast<juce::TextButton*>(component)) {++caps;check(component->isEnabled()==before.loaded,"Panel buttons are enabled only for the native firmware engine");}
            if(component->getComponentID().startsWith("panel.card.")) {++slots;check(component->isEnabled(),"PCM socket exposes its context menu");}
            check(panel->getLocalBounds().contains(component->getBounds()),"No hardware component clipped by rack bounds");
        }
        auto* volume=dynamic_cast<juce::Slider*>(panel->findChildWithID("panel.volume"));
        check(caps==6 && slots==4 && volume && volume->isEnabled(),"Six physical buttons, four slots and working master volume");
        editor->setVisible(true);
        auto* config=dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"));
        auto* zoom=dynamic_cast<juce::ComboBox*>(settings->page(0).findChildWithID("view.zoom"));
        check(config && zoom && zoom->getNumItems()==8,"Config has all eight D-20 zoom levels");
        for(int percent=75;percent<=250;percent+=25) {
            config->onClick();
            zoom->setSelectedId(percent,juce::dontSendNotification);
            zoom->onChange();
            const auto scaled=[&](int units){return juce::roundToInt(units*percent*.01);};
            check(editor->getWidth()==scaled(U110FrontPanel::panelWidth) &&
                  editor->getHeight()==scaled(U110Editor::settingsHeight),
                  "Zoom changes both dimensions of the open editor");
            const auto point=editor->getLocalPoint(zoom,zoom->getLocalBounds().getCentre());
            const auto* target=editor->getComponentAt(point);
            check(target && (target==zoom || zoom->isParentOf(target)),"Scaled zoom selector remains clickable");
            check(settings->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) &&
                  editor->getHeight()==scaled(U110Editor::closedHeight),"Closing settings retains compact zoom");
        }
        config->onClick();
        zoom->setSelectedId(100,juce::dontSendNotification);
        zoom->onChange();
        settings->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        constexpr int scale=2;
        auto image = renderTestFrame(*editor, scale);
        if (file!=juce::File{}) {
            auto stream=file.createOutputStream();check(bool(stream) && stream->setPosition(0) && stream->truncate().wasOk(),"Screenshot destination");
            check(juce::PNGImageFormat().writeImageToStream(image,*stream),"Editor PNG render");
        }
        if (rackFile!=juce::File{}) {
            auto rack = renderTestFrame(*panel, scale);
            auto stream=rackFile.createOutputStream();
            check(bool(stream) && stream->setPosition(0) && stream->truncate().wasOk(),"Rack screenshot destination");
            check(juce::PNGImageFormat().writeImageToStream(rack,*stream),"Rack PNG render");
        }
        config->onClick();
        zoom->setSelectedId(150,juce::dontSendNotification);
        zoom->onChange();
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> reopened(p.createEditor());
        check(reopened->getHeight()==U110Editor::closedHeight*3/2,"Zoom survives editor reopening");
    }
    p.editorZoom=100;
    check(before.boot==p.session.view().boot && before.generation==p.session.view().generation,"Editor reopening preserves processor session");
}
void firmwareChoices(const char* single,const char* both) {
    U110Processor processor;
    check(processor.session.request(single) && settled(processor).firmwareVersions==std::vector<std::string>{"2.00"},
          "Only the present firmware is discovered");
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    auto* overlay=dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"));
    auto* config=dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"));
    check(overlay && config,"Config opens for version selection");
    config->onClick();
    auto* selector=dynamic_cast<juce::ComboBox*>(overlay->page(0).findChildWithID("rom.firmwareVersion"));
    auto* label=dynamic_cast<juce::Label*>(overlay->page(0).findChildWithID("rom.firmwareLabel"));
    check(selector && label && !selector->isVisible() && label->getText().contains("2.00"),
          "A single version is shown as text without a selector");
    check(processor.session.request(both) && settled(processor).firmwareVersion=="2.03",
          "Both images load the latest validated version by default");
    config->onClick();
    check(selector->isVisible() && selector->getNumItems()==2 && selector->getText()=="2.03",
          "The selector shows each distinct local firmware version once");
    selector->setSelectedId(1,juce::dontSendNotification);
    selector->onChange();
    check(settled(processor).firmwareVersion=="2.00","Selecting 2.00 boots the corresponding image");
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    U110Processor restored;
    restored.setStateInformation(state.getData(),int(state.getSize()));
    check(settled(restored).firmwareVersion=="2.00","Project restore preserves the selected firmware");
    check(restored.session.request(both,{},"2.03") && settled(restored).firmwareVersion=="2.03",
          "The same folder can switch back to 2.03");
    std::cout<<"PASS: one-ROM Config, two-ROM selector, duplicate aliases, firmware switch and project restore\n";
}
juce::MouseEvent capEvent(juce::Component& key,int flags) {
    const auto centre=key.getLocalBounds().getCentre().toFloat();
    const auto now=juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),centre,
            juce::ModifierKeys(flags),1,0,0,0,0,&key,&key,now,centre,now,1,false};
}

void interruptedPanelGestures() {
    unsigned held=0,releases=0,cancelled=0;
    U110FrontPanel panel;
    panel.bindButtons([&](unsigned bit,bool down) {
        if(down) held|=1u<<bit;
        else {held&=~(1u<<bit);++releases;}
    },[&](unsigned bit){held&=~(1u<<bit);++cancelled;});
    panel.setPanelEnabled(true);
    auto& part=*panel.findChildWithID("panel.part");
    auto& inc=*panel.findChildWithID("panel.inc");
    auto& dec=*panel.findChildWithID("panel.dec");
    const auto press=[](juce::Component& c){c.mouseDown(capEvent(c,juce::ModifierKeys::leftButtonModifier));};
    const auto up=[](juce::Component& c){c.mouseUp(capEvent(c,0));};
    const int command=juce::ModifierKeys::leftButtonModifier|juce::ModifierKeys::commandModifier;
    part.mouseDown(capEvent(part,command));
    panel.cancelGestures();
    up(part);
    check(!held && !releases,"Late command release cannot latch PART");
    press(inc);
    press(dec);
    up(inc);
    check(held==16 && cancelled==1 && !releases,"New down cancels a missing up without replay");
    up(dec);
    part.mouseDown(capEvent(part,command));
    up(part);
    press(inc);
    check(held==33,"Latched PART and real INC press are simultaneous");
    panel.setPanelEnabled(false);
    up(inc);
    press(dec);
    check(!held && releases==1 && cancelled==3,"Disabling cancels the whole chord");
    panel.setPanelEnabled(true);
    press(inc);
    up(inc);
    check(!held && releases==2,"Next tap works after re-enable");
}

void pausedPanel(const char* directory) {
    U110Processor processor;
    check(processor.session.request(directory) && settled(processor).loaded,"Paused panel ROM load");
    processor.prepareToPlay(48000,256);
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    const auto resume=[&](const char* expected) {
        for(int i=0;i<120;++i) processor.processBlock(audio,midi);
        LoaderSession::PanelState live;
        check(!processor.session.audioFault() && processor.session.nativePanel(live) &&
              live.panel.lcd.row(0).find(expected)==0,"Paused gesture changed the wrong patch");
    };
    resume("P-01");
    const auto open=[&] {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorAndMakeActive());
        editor->setVisible(true);
        return editor;
    };
    auto editor=open();
    const auto key=[&](const char* id)->juce::Component& {
        auto* panel=editor->findChildWithID("frontPanel");
        auto* button=panel ? panel->findChildWithID(id) : nullptr;
        check(button && button->isEnabled(),"Editor switch enabled");
        return *button;
    };
    auto& inc=key("panel.inc");
    inc.mouseDown(capEvent(inc,juce::ModifierKeys::leftButtonModifier));
    check(dynamic_cast<juce::Button&>(inc).isDown(),"Editor accepted down while paused");
    editor->setVisible(false);
    check(!dynamic_cast<juce::Button&>(inc).isDown(),"Hidden editor cancelled held cap");
    editor->setVisible(true);
    inc.mouseUp(capEvent(inc,0));
    resume("P-01");
    inc.mouseDown(capEvent(inc,juce::ModifierKeys::leftButtonModifier));
    processor.editorBeingDeleted(editor.get());
    editor.reset();
    editor=open();
    resume("P-01");
    const auto tap=[&](const char* id) {
        auto& button=key(id);
        button.mouseDown(capEvent(button,juce::ModifierKeys::leftButtonModifier));
        button.mouseUp(capEvent(button,0));
    };
    tap("panel.inc");
    editor->setVisible(false);
    resume("P-02");
    editor->setVisible(true);
    tap("panel.dec");
    resume("P-01");
    // Leave the host fully suspended and wait for idle firmware service.
    tap("panel.inc");
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(4);
    LoaderSession::PanelState live;
    while(std::chrono::steady_clock::now()<end) {
        if(processor.session.nativePanel(live) && live.panel.lcd.row(0).find("P-02")==0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(live.panel.lcd.row(0).find("P-02")==0,"Idle worker handles taps without host callbacks");
    resume("P-02");
    processor.editorBeingDeleted(editor.get());
    std::cout<<"PASS: suspended panel, hide, reopen and resumed firmware taps\n";
}

void romPlayNavigation(const char* directory) {
    U110Processor processor;
    check(processor.session.request(directory) && settled(processor).loaded,"ROM Play fixture loads pinned ROMs");
    processor.prepareToPlay(48000,256);
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    const auto render=[&](unsigned blocks) {
        for(unsigned block=0;block<blocks;++block) {
            midi.clear();
            processor.processBlock(audio,midi);
            check(!processor.session.audioFault(),"ROM Play must keep the processor running");
        }
    };
    render(1);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor.createEditor());
    auto* panel=editor->findChildWithID("frontPanel");
    check(panel!=nullptr,"ROM Play uses the actual panel");
    const auto tap=[&](const char* id) {
        auto* button=dynamic_cast<juce::TextButton*>(panel->findChildWithID(juce::String("panel.")+id));
        check(button && button->isEnabled(),"Native ROM Play switch is active");
        button->setState(juce::Button::buttonDown);
        render(12);
        button->setState(juce::Button::buttonNormal);
        render(26);
    };
    const auto screen=[&] {
        NativeState live;
        check(processor.session.nativeState(live),"Native panel state is available");
        return live.panel.lcd;
    };
    for(const auto* key:{"edit","cursorRight","cursorRight","inc","cursorRight","cursorRight","inc"})
        tap(key);
    check(screen().row(0).find("UTL:ROM PLY")==0,"Firmware has entered ROM Play");
    for(unsigned n=0;n<12;++n) {
        const auto song="I-0"+std::to_string(1+n%4);
        check(screen().row(1).find(song)!=std::string::npos,"Right cycles through the four internal demos");
        tap("cursorRight");
    }
    tap("cursorLeft");
    check(screen().row(1).find("I-04:NoOne Home")!=std::string::npos,"Left wraps back to the fourth demo");
    const auto generation=processor.session.view().memoryGeneration;
    check(processor.session.requestBoot(false) && settled(processor).loaded,"Warm boot from ROM Play completes");
    render(1);
    check(processor.session.audioGeneration()>generation && screen().row(0).find("P-01:Ac.Piano")==0,
          "Warm boot takes over from the retained ROM Play state");
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
    processor.processBlock(audio,midi);
    render(10);
    check(audio.getMagnitude(0,audio.getNumSamples())>.001f,"Warm boot restores native playback");
    processor.releaseResources();
    std::cout<<"PASS: ROM Play cursor wrap, continued operation and Warm boot on the actual editor\n";
}
void panelDuringMidi(const char* directory) {
    for(const auto profile:{std::pair<double,int>{48000,64},{48000,256},{48000,512},{44100,256},{96000,256}}){
        U110Processor processor;processor.session.request(directory);check(settled(processor).loaded,"Panel stress loads original ROMs");processor.prepareToPlay(profile.first,profile.second);
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* panel=editor->findChildWithID("frontPanel");auto* inc=dynamic_cast<juce::TextButton*>(panel->findChildWithID("panel.inc"));
        check(inc && inc->isEnabled(),"Panel stress uses the actual editor switch callback");
        juce::AudioBuffer<float> audio(2,profile.second);juce::MidiBuffer midi;
        const auto render=[&](unsigned frames){while(frames){const auto n=std::min<unsigned>(frames,profile.second);audio.setSize(2,int(n),false,false,true);processor.processBlock(audio,midi);check(processor.session.audioFault()==0,"Repeated real panel clicks during MIDI do not fault or require Panic");check(std::isfinite(audio.getMagnitude(0,int(n))),"Panel stress audio remains finite");frames-=n;}};
        for(unsigned click=0;click<32;++click){
            if(click%4==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
            inc->setState(juce::Button::buttonDown);render(unsigned(profile.first*.05));inc->setState(juce::Button::buttonNormal);render(unsigned(profile.first*.15));
            if(click%4==2)midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
            NativeState live;const auto expected="P-"+std::string(click+2<10?"0":"")+std::to_string(click+2)+":";
            const bool published=processor.session.nativeState(live);
            if(!published || live.panel.lcd.row(0).find(expected)!=0)std::cerr<<"Panel stress rate="<<profile.first<<" buffer="<<profile.second<<" click="<<click<<" expected="<<expected<<" actual="<<live.panel.lcd.row(0)<<'\n';
            check(published && live.panel.lcd.row(0).find(expected)==0,"Every repeated GUI click advances firmware patch including the former P-14 failure");
        }
    }
}
void indicatorPresentation(const juce::File& preview={}) {
    U110FrontPanel panel;panel.setSize(U110FrontPanel::panelWidth,U110FrontPanel::panelHeight);
    u110::PanelFrame frame;frame.lcd.displayKnown=frame.lcd.displayEnabled=true;frame.lcd.ddramKnown.fill(true);frame.lcd.ddram.fill(' ');
    for(unsigned row=0;row<8;++row){frame.lcd.cgram[56+row]=12;frame.lcd.cgramKnown[56+row]=true;}
    const std::string title="P-01:Indicators",prefix="MIDI";std::copy(title.begin(),title.end(),frame.lcd.ddram.begin());std::copy(prefix.begin(),prefix.end(),frame.lcd.ddram.begin()+40);
    for(unsigned i=0;i<6;++i){frame.lcd.ddram[44+2*i]=7;frame.lcd.ddram[45+2*i]=std::uint8_t('1'+i);}
    const auto render = [&] { return renderTestFrame(panel); };
    const auto red=[](juce::Colour c){return c.getRed()>200 && c.getGreen()<130 && c.getBlue()<130;};
    for(unsigned latch=0;latch<4;++latch){frame.leds.write(0x1200,std::uint8_t(latch));panel.updateLive(frame);const auto image=render();
        check(red(image.getPixelAt(747,42))==!(latch&1),"PART top-centre lens is red only for active-low firmware D0");
        check(red(image.getPixelAt(747,94))==!(latch&2),"EDIT top-centre lens is red only for active-low firmware D1");
        for(const auto* id:{"panel.cursorLeft","panel.cursorRight","panel.dec","panel.inc"}){auto* cap=panel.findChildWithID(id);check(cap && cap->getWidth()==50 && cap->getHeight()==24 && !red(image.getPixelAt(cap->getX()+25,cap->getY()+6)),"Four cursor and value buttons have uniform caps without lamps");}
    }
    const auto idle=render();MidiActivityDisplay::Lights lights;lights.all=true;lights.channels[1]=true;panel.setMidiActivity(lights);const auto active=render();
    const auto green=active.getPixelAt(1380,44);check(green.getGreen()>200 && green.getRed()<150 && green.getBlue()<150,"MIDI MESSAGE lens is green");
    juce::Rectangle<int> changed;
    for(int x=1340;x<1420;++x)for(int y=36;y<80;++y)
        if(idle.getPixelAt(x,y)!=active.getPixelAt(x,y))changed=changed.getUnion({x,y,1,1});
    check(changed==juce::Rectangle<int>(1368,42,24,5),"MIDI MESSAGE activity lights exactly the bar below its label");
    bool lcdChanged=false;for(int x=408;x<650;++x)for(int y=69;y<100;++y)lcdChanged|=idle.getPixelAt(x,y)!=active.getPixelAt(x,y);
    check(lcdChanged && frame.lcd.row(1)[7]=='2',"Actual LCD renderer changes channel 2 to star without changing firmware data");
    panel.setMidiActivity({});const auto restored=render();bool equal=true;for(int x=0;x<1440;++x)for(int y=0;y<148;++y)equal&=idle.getPixelAt(x,y)==restored.getPixelAt(x,y);
    check(equal,"Clearing activity restores every panel pixel exactly");
    if(preview!=juce::File{}){
        frame.leds.write(0x1200,0);panel.updateLive(frame);panel.setMidiActivity(lights);
        auto image = renderTestFrame(panel, 2);
        auto stream=preview.createOutputStream();check(stream && stream->setPosition(0) && stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,*stream),"Saved synthetic all-indicators fixture preview");
    }
}
void hostActivity() {
    U110Processor processor;processor.prepareToPlay(48000,64);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());auto* panel=editor->findChildWithID("frontPanel");
    const auto isLit = [&] {
        return renderTestFrame(*panel).getPixelAt(1380, 44).getGreen() > 200;
    };
    check(!isLit(),"New actual editor MIDI lamp is idle");juce::AudioBuffer<float> audio(2,64);juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(2,60,juce::uint8(100)),0);midi.addEvent(juce::MidiMessage::controllerEvent(3,7,100),0);midi.addEvent(juce::MidiMessage::midiClock(),0);
    const std::uint8_t data[]={0x41,0x10};midi.addEvent(juce::MidiMessage::createSysExMessage(data,2),0);processor.processBlock(audio,midi);
    const auto snapshot=processor.midiActivity.snapshot();check(snapshot.all==4 && snapshot.channels[1]==1 && snapshot.channels[2]==1 && snapshot.channels[0]==0,"Host callback counts all external message types independently of loaded ROMs and part routing");
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(500);
    while(!isLit() && std::chrono::steady_clock::now()<end){std::this_thread::sleep_for(std::chrono::milliseconds(5));juce::Timer::callPendingTimersSynchronously();}
    check(isLit(),"Real editor timer displays the callback MIDI activity");
    processor.requestAudition();processor.processBlock(audio,midi);check(processor.midiActivity.snapshot().all==snapshot.all,"Audition without loaded firmware does not flash the MIDI indicator");
    // Allow for delayed GUI timer delivery on shared CI runners. The unit test checks the 120 ms hold.
    const auto expiry=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(isLit() && std::chrono::steady_clock::now()<expiry){std::this_thread::sleep_for(std::chrono::milliseconds(5));juce::Timer::callPendingTimersSynchronously();}
    check(!isLit(),"Actual editor lamp expires while no further audio callbacks run");
    check(processor.session.audioFault()==0,"System/SysEx activity observation does not change native input acceptance");
}
}
#if JUCE_MAC
void checkHostedClick();
#endif
int main(int argc,char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    try {
        if (argc == 4 && std::string(argv[1]) == "--endurance") { endurance(argv[2], std::stoi(argv[3])); return 0; }
        if (argc == 10 && (std::string(argv[1]) == "--benchmark" || std::string(argv[1]) == "--idle-benchmark")) { performance::benchmark(argv); return 0; }
#if JUCE_MAC
        if(argc==2 && std::string(argv[1])=="--hosted-click") {
            checkHostedClick();
            interruptedPanelGestures();
            return 0;
        }
#endif
        if(argc==4 && std::string(argv[1])=="--au-direct-midi") {
            testAuDirectInput({},argv[2],argv[3]);
            return 0;
        }
        if (argc == 3 && std::string(argv[1]) == "--compatibility") {
            testStateCompatibility(argv[2]);
            return 0;
        }
        if(argc==2 && std::string(argv[1])=="--default-store") {
            testDefaultStore();
            return 0;
        }
        if((argc==3 || argc==4) && std::string(argv[1])=="--user-defaults") {
            testUserDefaults(argv[2],argc==4?juce::File(juce::String(argv[3])):juce::File{});
            return 0;
        }
        if(argc==3 && std::string(argv[1])=="--panic-stress") {
            panicStress(argv[2]);
            return 0;
        }
        if(argc==3 && std::string(argv[1])=="--paused-panel") {
            pausedPanel(argv[2]);
            return 0;
        }
        if(argc==2 && std::string(argv[1])=="--first-config") {
            firstConfigDuringStartup();
            return 0;
        }
        if(argc==2 && std::string(argv[1])=="--synthetic-worker") {
            transportChecks();
            recoveryAdvice();
            handoverAndRecovery();
            testMidiWorkerRecovery();
            testAuDirectInput(syntheticRomHooks(),nullptr,nullptr);
            hostResumesDuringIdleReset();
            overlappingProjectRestores();
            firstConfigDuringStartup();
            startupRace();
            std::cout<<"PASS: "<<checks<<" synthetic worker race and restore checks\n";
            return 0;
        }
        if((argc==5 || argc==6) && std::string(argv[1])=="--pcm-cards") {
            pcmCardConfiguration(argv[2],argv[3],argv[4],argc==6?juce::File(juce::String(argv[5])):juce::File{});
            std::cout<<"PASS: "<<checks<<" PCM card UI, firmware and persistence checks\n";
            return 0;
        }
        if(argc==3 && std::string(argv[1])=="--rom-persistence") {
            romPersistence(argv[2]);
            std::cout<<"PASS: "<<checks<<" ROM default and standalone restore checks\n";
            return 0;
        }
        if(argc==3 && std::string(argv[1])=="--idle-cpu"){runIdleCpuProbe(argv[2]);return 0;}
        if(argc==5 && std::string(argv[1])=="--menus-preview"){
            U110Processor processor;processor.session.request(argv[2]);check(settled(processor).loaded,"Menu preview ROM load");processor.prepareToPlay(48000,256);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;processor.processBlock(audio,midi);const juce::File editorFile(juce::String::fromUTF8(argv[3]));picture(processor,editorFile,juce::File(juce::String::fromUTF8(argv[4])));
            std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());auto* settings=dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"));for(const auto* name:{"config","sysex","tools"}){dynamic_cast<juce::TextButton*>(editor->findChildWithID(juce::String("menu.")+name))->onClick();auto image = renderTestFrame(*editor);auto stream=editorFile.getSiblingFile(juce::String("U110-")+JucePlugin_VersionString+"-"+name+"-preview.png").createOutputStream();check(stream && stream->setPosition(0) && stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,*stream),"Saved actual settings preview");settings->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));}std::cout<<"PASS: "<<checks<<" menu preview checks\n";return 0;
        }
        if(argc==4 && std::string(argv[1])=="--rom-versions"){firmwareChoices(argv[2],argv[3]);return 0;}
        if(argc==3 && std::string(argv[1])=="--rom-play"){romPlayNavigation(argv[2]);return 0;}
        if(argc==3 && std::string(argv[1])=="--multi-output"){runMultiOutputHostTests(argv[2]);return 0;}
        runMultiOutputHostTests(nullptr);
        if(argc==3 && std::string(argv[1])=="--part-editing"){runPartEditingHostTests(argv[2],{});return 0;}
        if(argc==3 && std::string(argv[1])=="--indicator-preview"){indicatorPresentation(juce::File(juce::String::fromUTF8(argv[2])));hostActivity();std::cout<<"PASS: "<<checks<<" indicator presentation checks\n";return 0;}
        if((argc==3 || argc==4) && std::string(argv[1])=="--native-ports"){runNativePortTests(argv[2],argc==4?argv[3]:nullptr);return 0;}
        runNativePortTests(nullptr);
        indicatorPresentation();
        hostActivity();
        if(argc==3 && std::string(argv[1])=="--panel-midi-stress") {panelDuringMidi(argv[2]);std::cout<<"PASS: "<<checks<<" editor panel/MIDI stress checks\n";return 0;}
        interruptedPanelGestures();
        U110FrontPanel drawn;drawn.setSize(U110FrontPanel::panelWidth,U110FrontPanel::panelHeight);
        unsigned observed=99;bool down=false;drawn.bindButtons([&](unsigned bit,bool state){observed=bit;down=state;});drawn.setPanelEnabled(true);
        const char* ids[]={"panel.part","panel.cursorLeft","panel.cursorRight","panel.edit","panel.dec","panel.inc"};const unsigned bits[]={0,2,3,1,4,5};
        for(unsigned i=0;i<6;++i){auto* button=dynamic_cast<juce::TextButton*>(drawn.findChildWithID(ids[i]));button->setState(juce::Button::buttonDown);check(observed==bits[i] && down,"Physical GUI cap maps to the correct native switch bit");button->setState(juce::Button::buttonNormal);check(!down,"Physical GUI cap sends release");}drawn.setPanelEnabled(false);
        drawn.setPanelEnabled(true);
        unsigned heldButtons=0;
        drawn.bindButtons([&](unsigned bit,bool pressed){if(pressed)heldButtons|=1u<<bit;else heldButtons&=~(1u<<bit);});
        auto* part=dynamic_cast<juce::TextButton*>(drawn.findChildWithID("panel.part"));
        auto* right=dynamic_cast<juce::TextButton*>(drawn.findChildWithID("panel.cursorRight"));
        const auto mouse=[](juce::Component* target,int flags){
            const juce::Point<float> centre{25,12};
            const auto now=juce::Time::getCurrentTime();
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),centre,
                juce::ModifierKeys(flags),0,0,0,0,0,target,target,now,centre,now,1,false);
        };
        unsigned selectedSocket=99;
        drawn.bindCardMenus([&](unsigned slot,juce::Component&){selectedSocket=slot;});
        constexpr const char* sockets[]{"upperLeft","upperRight","lowerLeft","lowerRight"};
        for(unsigned slot=0;slot<4;++slot) {
            auto* target=drawn.findChildWithID(juce::String("panel.card.")+sockets[slot]);
            selectedSocket=99;
            target->mouseDown(mouse(target,juce::ModifierKeys::leftButtonModifier));
            check(selectedSocket==99,"A normal click does not open slot operations");
            target->mouseDown(mouse(target,juce::ModifierKeys::rightButtonModifier));
            check(selectedSocket==slot,"Right-click dispatches the correct card socket");
        }
        const auto commandClick=[&](juce::Component* button){
            button->mouseDown(mouse(button,juce::ModifierKeys::commandModifier|juce::ModifierKeys::leftButtonModifier));
            button->mouseUp(mouse(button,juce::ModifierKeys::commandModifier));
        };
        for(const auto* id:{"panel.cursorLeft","panel.cursorRight","panel.edit","panel.dec","panel.inc"}) {
            commandClick(drawn.findChildWithID(id));
            check(heldButtons==0,"Only PART/JUMP can stay held after Command-click");
        }
        commandClick(part);check(heldButtons==1,"Command-click keeps PART/JUMP held after mouse-up");
        static_cast<juce::Component*>(right)->mouseDown(mouse(right,juce::ModifierKeys::leftButtonModifier));
        check(heldButtons==9,"PART/JUMP and Right reach the native switch callback together");
        static_cast<juce::Component*>(right)->mouseUp(mouse(right,0));
        check(heldButtons==0,"Completing the normal click releases the combination");
        commandClick(part);commandClick(part);check(heldButtons==0,"Command-click again cancels a hold");
        commandClick(part);drawn.setPanelEnabled(false);
        check(heldButtons==0,"Disabling the panel releases held buttons");
        auto lcdFixture=std::make_shared<u110::ProbeResult>();
        lcdFixture->lcd.displayKnown=true;lcdFixture->lcd.displayEnabled=true;
        lcdFixture->lcd.ddram.fill(' ');lcdFixture->lcd.ddramKnown.fill(true);
        lcdFixture->lcd.ddram[0]=0;lcdFixture->lcd.cgramKnown.fill(true);
        drawn.update(lcdFixture);
        const auto renderPanel=[&] {
            auto frame = renderTestFrame(drawn);
            juce::MemoryOutputStream bytes;
            check(juce::PNGImageFormat().writeImageToStream(frame, bytes), "Encode panel test frame");
            return bytes.getMemoryBlock();
        };
        const auto emptyGlyph=renderPanel();
        auto uploaded=std::make_shared<u110::ProbeResult>(*lcdFixture);uploaded->lcd.cgram[0]=31;drawn.update(uploaded);
        const auto glyph=renderPanel();check(emptyGlyph!=glyph,"Uploaded CGRAM bits affect the actual LCD renderer");
        auto lamp=std::make_shared<u110::ProbeResult>(*uploaded);lamp->leds.initialized=true;lamp->leds.latch=2;drawn.update(lamp);
        check(renderPanel()!=glyph,"Native Part lamp latch affects panel rendering");
        check(lcdFixture->lcd.cgram[0]==0 && uploaded->leds.initialized==false,"Panel painting leaves snapshots untouched");
        U110Processor first,second;
        check(first.getTotalNumInputChannels()==0 && first.getTotalNumOutputChannels()==2,"Stereo synth buses");
        auto layout=first.getBusesLayout();layout.outputBuses.set(0,juce::AudioChannelSet::mono());
        check(!first.isBusesLayoutSupported(layout),"Mono output refused");
        check(first.acceptsMidi() && first.producesMidi() && first.hasEditor(),"Shell capabilities");
        check(first.nativeSysex.view().input.isEmpty() && first.nativeSysex.view().output.isEmpty(),"Native SysEx starts disconnected and never auto-sends");
        callback(first);picture(first);
        const auto temp=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("u110-shell-test","",false);
        check(temp.createDirectory().wasOk(),"Fixture directory");
        struct Cleanup {juce::File file;~Cleanup(){file.deleteRecursively();}} cleanup{temp};
        first.session.request(temp.getFullPathName().toStdString());
        check(settled(first).message.find("Missing required ROM")!=std::string::npos,"Missing ROM failure surfaced");
        const auto rom=temp.getChildFile("roland_u110_pgm_(15179960).bin");
        check(rom.replaceWithText("wrong"),"Wrong-size fixture");first.session.request(temp.getFullPathName().toStdString());
        check(settled(first).message.find("Wrong size")!=std::string::npos,"Wrong-size ROM refused");
        juce::MemoryBlock corrupt(65536,true);check(rom.replaceWithData(corrupt.getData(),corrupt.getSize()),"Corrupt fixture");
        first.session.request(temp.getFullPathName().toStdString());
        check(settled(first).message.find("SHA-256 mismatch")!=std::string::npos,"Same-size corrupt ROM refused");
        check(!settled(first).loaded && !second.session.view().loaded,"Independent processor instances");
        check(!first.session.request("relative/path"),"Relative folder rejected");
        const auto weird=temp.getChildFile("a & b <c>").getFullPathName();
        first.session.request(weird.toStdString());settled(first);
        first.masterGain.store(0.42f);juce::MemoryBlock state;first.getStateInformation(state);
        check(state.getSize()<8192,"Host state bounded and contains no ROM payload");
        second.setStateInformation(state.getData(),int(state.getSize()));
        check(settled(second).referenceDirectory==weird.toStdString(),"XML escaping and asynchronous folder restore");
        check(second.masterGain.load()==.75f,"An unavailable ROM folder preserves master volume");
        const auto before=second.session.view().referenceDirectory;
        second.setStateInformation(nullptr,0);
        check(second.session.view().referenceDirectory==before,"Malformed state preserves folder");
        juce::XmlElement bad("U110LoaderState");bad.setAttribute("schema","99");bad.setAttribute("romFolder",fixturePath("tmp/invalid"));
        juce::MemoryBlock badState;juce::AudioProcessor::copyXmlToBinary(bad,badState);
        second.setStateInformation(badState.getData(),int(badState.getSize()));
        check(second.session.view().referenceDirectory==before,"Future schema rejected without replacing state");
        second.session.request(weird.toStdString());settled(second);
        juce::XmlElement legacy("U110LoaderState");legacy.setAttribute("schema","1");legacy.setAttribute("romFolder","");
        second.masterGain.store(.6f);
        juce::MemoryBlock legacyState;juce::AudioProcessor::copyXmlToBinary(legacy,legacyState);second.setStateInformation(legacyState.getData(),int(legacyState.getSize()));
        settled(second);
        juce::AudioBuffer<float> legacyAudio(2,32);
        juce::MidiBuffer legacyMidi;
        second.processBlock(legacyAudio,legacyMidi);
        check(std::abs(second.masterGain.load()-0.75f)<0.0001f,"Schema 1 remains loadable with default master volume");
        first.session.request(weird.toStdString());first.session.request("");
        check(!settled(first).loaded && first.session.view().referenceDirectory.empty(),"Latest pending request wins and can unload");
        callback(second);
        if (argc>1) {
            check(argc>=2 && argc<=5,"Usage: U110ShellTest [ROM_DIRECTORY [EDITOR.png [RACK.png [DEMO.wav]]]]");
            first.session.request(argv[1]);second.session.request(argv[1]);
            auto a=settled(first),b=settled(second);
            check(a.loaded && b.loaded && a.boot && b.boot,a.message.c_str());
            check(a.boot->reason=="cycle_budget" && a.boot->playback.frameRate==32000 && a.boot->lcd.row(0)=="P-01:Ac.Piano   " && a.boot->analog.lastSample==614,"Native private-ROM boot checkpoint");
            check(a.boot!=b.boot && a.boot->cpuRegistersSha256==b.boot->cpuRegistersSha256,"Independent identical boot results");
            for(unsigned schema:{1u,2u,3u}) {
                U110Processor migrated;juce::XmlElement old("U110LoaderState");old.setAttribute("schema",int(schema));old.setAttribute("romFolder",juce::String::fromUTF8(argv[1]));if(schema>=2)old.setAttribute("volume",.42);if(schema>=3)old.setAttribute("engine","piano");
                juce::MemoryBlock saved;juce::AudioProcessor::copyXmlToBinary(old,saved);migrated.setStateInformation(saved.getData(),int(saved.getSize()));auto loaded=settled(migrated);
                check(loaded.loaded && loaded.boot->playback.frameRate==32000,"Legacy schemas 1/2/3 migrate to native U-110 with original ROMs");
                migrated.getStateInformation(saved);auto current=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));check(current && current->getStringAttribute("engine")=="native","Migrated states save as native only");
            }
            first.masterGain.store(0.75f);callback(first,true);audible(first,argc==5?juce::File(juce::String::fromUTF8(argv[4])):juce::File{});
            picture(first,argc>=3?juce::File(juce::String::fromUTF8(argv[2])):juce::File{},argc>=4?juce::File(juce::String::fromUTF8(argv[3])):juce::File{});picture(first);
            first.getStateInformation(state);U110Processor restored;
            restored.setStateInformation(state.getData(),int(state.getSize()));
            check(settled(restored).loaded && restored.session.view().boot->lcd.row(0)==a.boot->lcd.row(0),"Host folder state reloads validated external ROMs");
            first.prepareToPlay(48000,256);juce::AudioBuffer<float> held(2,256);juce::MidiBuffer heldMidi;
            heldMidi.addEvent(juce::MidiMessage::noteOn(1,67,juce::uint8(100)),0);first.processBlock(held,heldMidi);
            check(held.getMagnitude(0,256)>0.001f,"Working piano active before replacement");
            const auto valid=first.session.view();first.session.request(temp.getFullPathName().toStdString());
            auto failed=settled(first);
            check(failed.loaded && failed.boot==valid.boot && failed.referenceDirectory==valid.activeDirectory,"Failed replacement preserves loaded session and saved good folder");
            check(second.session.view().boot==b.boot,"Failure in one instance cannot change another");
            first.processBlock(held,heldMidi);check(held.getMagnitude(0,256)>0.001f,"Failed ROM replacement preserves audible playback");
            first.session.request("");check(!settled(first).loaded,"Live piano unload completes");
            first.processBlock(held,heldMidi);check(held.getMagnitude(0,256)==0,"Unload clears audio at the next callback boundary");first.releaseResources();
            U110Processor native;native.session.request(argv[1]);auto nv=settled(native);
            check(nv.loaded && nv.boot->playback.frameRate==32000,"Default load prepares only native U-110 on the worker");native.prepareToPlay(48000,512);
            juce::AudioBuffer<float> na(2,512);juce::MidiBuffer nm;nm.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),128);native.processBlock(na,nm);
            check(na.getMagnitude(0,128)==0 && na.getMagnitude(128,384)>0.0001f,"Native MIDI retains host sample offsets plus firmware UART timing");
            nm.addEvent(juce::MidiMessage::noteOff(1,60),0);native.processBlock(na,nm);for(unsigned i=0;i<200;++i)native.processBlock(na,nm);
            check(na.getMagnitude(0,512)==0 && native.session.audioFault()==0 && native.getTailLengthSeconds()==60,"Native processor completes note-off and advertises conservative full-bank tails");
            native.requestAudition();native.processBlock(na,nm);for(unsigned i=0;i<10;++i)native.processBlock(na,nm);check(na.getMagnitude(0,512)>0.001f,"Native Audition plays through firmware");
            for(unsigned i=0;i<200;++i)native.processBlock(na,nm);check(na.getMagnitude(0,512)==0,"Native Audition releases automatically");
            const auto exportedFile=temp.getChildFile("native-current.syx");check(native.session.requestSysexFile(exportedFile.getFullPathName().toStdString(),SysexFileAction::ExportPatch),"Actual processor exports its current native patch");check(settled(native).loaded && exportedFile.existsAsFile(),"Processor export completes on worker");
            juce::MemoryBlock syx;check(exportedFile.loadFileAsData(syx),"Exported patch file read for round trip");const auto* begin=static_cast<const std::uint8_t*>(syx.getData());auto contents=u110::parsePatchFile(u110::Bytes(begin,begin+syx.getSize()));contents.packets[0].data[8]=2;auto edited=u110::encodeSysex(contents.packets);const auto importedFile=temp.getChildFile("native-edited.syx");check(importedFile.replaceWithData(edited.data(),edited.size()),"Edited SysEx fixture written");
            check(native.session.requestSysexFile(importedFile.getFullPathName().toStdString(),SysexFileAction::Import),"Actual processor imports edited patch through firmware");check(settled(native).boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"Imported patch reaches actual processor state");
            juce::MemoryBlock importedState;native.getStateInformation(importedState);U110Processor importRestore;importRestore.setStateInformation(importedState.getData(),int(importedState.getSize()));check(settled(importRestore).boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"Project state preserves the imported temporary patch before first callback");
            nm.addEvent(juce::MidiMessage::programChange(16,0),0);native.processBlock(na,nm);for(unsigned i=0;i<24;++i)native.processBlock(na,nm);
            {std::unique_ptr<juce::AudioProcessorEditor> editor(native.createEditor());auto* panel=editor->findChildWithID("frontPanel");auto* inc=dynamic_cast<juce::TextButton*>(panel->findChildWithID("panel.inc"));
                check(inc && inc->isEnabled(),"Actual native GUI Inc button is connected");inc->setState(juce::Button::buttonDown);for(unsigned i=0;i<12;++i)native.processBlock(na,nm);inc->setState(juce::Button::buttonNormal);for(unsigned i=0;i<24;++i)native.processBlock(na,nm);}
            NativeState live;check(native.session.nativeState(live) && live.panel.lcd.row(0).find("P-02:")==0,"GUI button changes the actual firmware patch and live LCD");
            native.getStateInformation(state);U110Processor nativeRestore;nativeRestore.setStateInformation(state.getData(),int(state.getSize()));
            check(settled(nativeRestore).loaded && nativeRestore.session.view().boot->lcd.row(0).find("P-02:")==0,"Schema 4 restores native patch RAM and selected program");
            auto invalidRam=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));invalidRam->setAttribute("patchSha256",juce::String::repeatedString("0",64));juce::MemoryBlock invalidState;juce::AudioProcessor::copyXmlToBinary(*invalidRam,invalidState);
            const auto stable=nativeRestore.session.view().generation;nativeRestore.setStateInformation(invalidState.getData(),int(invalidState.getSize()));check(nativeRestore.session.view().generation==stable,"Corrupted patch RAM cannot replace a valid native session");
            native.session.request(argv[1]);check(settled(native).boot->lcd.row(0).find("P-02:")==0,"Native reload retains the battery bank");native.processBlock(na,nm);
            nm.addEvent(juce::MidiMessage::programChange(16,59),0);native.processBlock(na,nm);for(unsigned i=0;i<24;++i)native.processBlock(na,nm);
            check(native.session.nativeState(live) && live.panel.lcd.row(0).find("P-60:")==0,"Host MIDI Program Change recalls a native full patch on the control channel");
            if(argc>=3) {const juce::File preview(juce::String::fromUTF8(argv[2]));picture(native,preview.getSiblingFile(preview.getFileNameWithoutExtension()+"-native.png"));
                std::unique_ptr<juce::AudioProcessorEditor> editor(native.createEditor());auto* settings=dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"));
                for(const auto* name:{"config","sysex","tools"}){dynamic_cast<juce::TextButton*>(editor->findChildWithID(juce::String("menu.")+name))->onClick();auto image = renderTestFrame(*editor);auto stream=preview.getSiblingFile(juce::String("U110-0.0.26-")+name+"-preview.png").createOutputStream();check(stream && stream->setPosition(0) && stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,*stream),"Settings preview rendered");settings->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));}}

            auto parked=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));parked->setAttribute("engine","piano");juce::MemoryBlock parkedState;juce::AudioProcessor::copyXmlToBinary(*parked,parkedState);
            native.setStateInformation(parkedState.getData(),int(parkedState.getSize()));check(settled(native).loaded && native.session.view().boot->lcd.row(0).find("P-02:")==0,"Legacy piano-tagged state migrates to native and preserves edited bank");native.processBlock(na,nm);
            native.session.request(argv[1]);check(settled(native).boot->lcd.row(0).find("P-02:")==0,"A stale native LCD/RAM snapshot cannot override restored patch RAM");native.processBlock(na,nm);
            native.session.request(temp.getFullPathName().toStdString());check(settled(native).loaded,"Failed native replacement retains the native engine");
            const auto completed=native.session.view().completed;native.session.requestPanic();native.processBlock(na,nm);check(na.getMagnitude(0,512)==0,"Native Panic is immediately silent");
            const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(native.session.view().completed==completed && std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(2));
            check(native.session.view().completed>completed && native.session.view().loaded,"Native Panic rebuilds on worker using retained ROMs");
            renderAfterPanic(native, na, nm);
            nm.addEvent(juce::MidiMessage::noteOn(1, 64, juce::uint8(100)), 0);
            for (unsigned i = 0; i < 11; ++i)
                renderAfterPanic(native, na, nm);
            check(na.getMagnitude(0, 512) > 0.001f, "Native sound recovers after Panic");
            native.session.request("");check(!settled(native).loaded,"Native unload completes");native.processBlock(na,nm);check(na.getMagnitude(0,512)==0,"Native unload silences at the next block");native.releaseResources();
            runPartEditingHostTests(argv[1],argc>=3?juce::File(juce::String::fromUTF8(argv[2])).getSiblingFile("U110-0.0.26-part-editor-preview.png"):juce::File{});
            panelDuringMidi(argv[1]);runLiveMidiTests(argv[1],false);runLiveMidiTests(argv[1],true);
        }
        std::cout << "PASS: " << checks << " JUCE loader/processor checks" << (argc>1?" including private ROMs":"; no Roland ROMs required") << '\n';
    } catch(const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
