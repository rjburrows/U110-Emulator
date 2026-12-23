#include "PluginEditor.h"
#include <thread>
#include <future>
#include <iostream>
void testDefaultStore();
void testUserDefaults(const char*, const juce::File&);

namespace {
using Host = juce::AudioProcessor;
using Action = U110Processor::DefaultAction;
using u110::startup::UserDefault;

void requireDefault(bool ok, const juce::String& detail) {
    if (!ok)
        throw std::runtime_error(detail.toStdString());
}
// The first successful audio callback publishes the firmware to SysEx.
// Only retry an explicitly deferred callback, never a failed transfer.
void startAudio(U110Processor& processor, juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
    processor.prepareToPlay(48000, 512);
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        const auto before = processor.diagnostics.deferredBlocks.load();
        processor.processBlock(audio, midi);
        if (processor.diagnostics.deferredBlocks.load() == before)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    throw std::runtime_error("All four startup callbacks deferred");
}
struct Sandbox {
    juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getNonexistentChildFile("u110-startup", "", false);
    juce::File config = root.getChildFile("rom-locations.xml");
    ~Sandbox() { root.deleteRecursively(); }
};
auto create(const Sandbox& box, Host::WrapperType type, LoaderSession::WorkerHooks hooks = {}) {
    Host::setTypeOfNextNewPlugin(type);
    const juce::ScopeGuard reset{[] { Host::setTypeOfNextNewPlugin(Host::wrapperType_Undefined); }};
    return std::make_unique<U110Processor>(nullptr, box.config, std::move(hooks));
}
LoaderView waitBoot(U110Processor& p) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (p.session.view().busy && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    auto view = p.session.view();
    requireDefault(!view.busy, "Startup timed out");
    return view;
}
void change(U110Processor& p, Action action, bool confirm = false) {
    const auto error = p.changeDefault(action, "2.03", confirm);
    requireDefault(error.isEmpty(), error);
}
juce::String status(U110Processor& p) {
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    return dynamic_cast<juce::Label*>(editor->findChildWithID("panel.status"))->getText();
}
void inspectConfig(U110Processor& p, bool valid, bool exists, const juce::File& previews = {}) {
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* dialog = dynamic_cast<U110SettingsOverlay*>(editor->findChildWithID("settings.dialog"));
    auto& page = dialog->page(0);
    const auto control = [&](const char* id) {
        auto* item = page.findChildWithID(id);
        requireDefault(item != nullptr, id);
        return item;
    };
    dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.config"))->onClick();
    requireDefault(
        control("default.mode")->isEnabled() == valid && control("default.restore")->isEnabled() == valid &&
            control("default.clear")->isEnabled() == exists && control("default.save")->isEnabled(),
        "Startup control availability");
    requireDefault((page.findChildWithID("default.standalone") != nullptr) ==
                       (p.wrapperType == Host::wrapperType_Standalone),
                   "Standalone-only launch preference");
    if (previews != juce::File{}) {
        auto& zoom = *dynamic_cast<juce::ComboBox*>(control("view.zoom"));
        for (int i = 0; i < zoom.getNumItems(); ++i) {
            zoom.setSelectedItemIndex(i, juce::sendNotificationSync);
            const auto children = page.getChildren();
            for (auto* a : children)
                if (a->isVisible()) {
                    requireDefault(page.getLocalBounds().contains(a->getBounds()), "Config bounds");
                    for (auto* b : children)
                        if (a != b && b->isVisible())
                            requireDefault(!a->getBounds().intersects(b->getBounds()), "Config overlap");
                }
            juce::Image image(juce::Image::RGB, editor->getWidth(), editor->getHeight(), true);
            juce::Graphics graphics(image);
            editor->paintEntireComponent(graphics, true);
            auto out = previews.getChildFile("config-" + juce::String(zoom.getSelectedId()) + ".png")
                           .createOutputStream();
            requireDefault(out && out->truncate().wasOk() &&
                               juce::PNGImageFormat().writeImageToStream(image, *out),
                           "Preview");
        }
    }
    dialog->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
}
} // namespace

void testDefaultStore() {
    Sandbox box;
    {
        const auto app = create(box, Host::wrapperType_Standalone);
        requireDefault(app->lcdContrast() == 90 && app->saveContrast(65), "Persist LCD contrast");
        const auto plugin = create(box, Host::wrapperType_VST3);
        requireDefault(plugin->lcdContrast() == 65 && !plugin->saveContrast(200), "Shared LCD preference");
        requireDefault(box.root.getChildFile("lcd-contrast.txt").replaceWithText("xyz") &&
                       plugin->lcdContrast() == 90, "Malformed LCD preference");
    }
    requireDefault(
        U110Editor::defaultQuestion(Action::save, false).isEmpty() &&
            U110Editor::defaultQuestion(Action::save, true).startsWith("Replace the shared default") &&
            U110Editor::defaultQuestion(Action::restore, true).contains("instance's current sound memory") &&
            U110Editor::defaultQuestion(Action::clear, true).startsWith("Delete the shared default"),
        "Confirmation prompts");
    UserDefault store(box.config, "2.03");
    u110::ProjectState sound, decoded;
    requireDefault(!store.read("2.03", decoded).exists, "No initial default");
    sound.firmware = "2.03";
    sound.savedAtMs = 123456789;
    sound.volume = .38f;
    auto memory = std::make_shared<u110::BatteryImage>();
    memory->backup[111] = 42;
    memory->external[12] = 71;
    sound.memory = memory;
    for (unsigned i = 0; i < 4; ++i)
        sound.cards[i] = {box.root.getChildFile(juce::String(i) + ".rom").getFullPathName().toStdString(),
                          std::string(64, char('a' + i)), 8 + i % 2, false};
    requireDefault(store.write(sound, true).isEmpty() && store.read("2.03", decoded).enabled &&
                       decoded.cards == sound.cards && decoded.memory->backup == memory->backup &&
                       decoded.memory->external == memory->external &&
                       juce::approximatelyEqual(decoded.volume, sound.volume),
                   "Full snapshot round trip");
    requireDefault(!store.read("2.00", decoded).valid, "Reject wrong revision");
    UserDefault earlier(box.config, "2.00");
    sound.firmware = "2.00";
    requireDefault(earlier.write(sound, false).isEmpty() && !earlier.read("2.00", decoded).enabled &&
                       store.read("2.03", decoded).enabled,
                   "Independent revision files");
    juce::MemoryBlock original;
    const auto file = store.path();
    requireDefault(file.loadFileAsData(original), "Read default fixture");
    sound.memory.reset();
    requireDefault(store.write(sound, false).isNotEmpty() && store.read("2.03", decoded).enabled,
                   "Failed verification preserves original");
    auto damaged = original;
    static_cast<char*>(damaged.getData())[0] ^= 1;
    for (auto size : {original.getSize(), original.getSize() - 1, std::size_t(1), std::size_t(70000)}) {
        damaged.setSize(size, true);
        requireDefault(file.replaceWithData(damaged.getData(), size) && !store.read("2.03", decoded).valid,
                       "Corrupt, truncated and oversized default rejected");
    }
    std::cout << "PASS: bounded default storage, integrity, independent firmware and four PCM references\n";
}

void testUserDefaults(const char* directory, const juce::File& previews) {
    Sandbox box;
    auto first = create(box, Host::wrapperType_Standalone);
    auto& p = *first;
    requireDefault(p.resumeOnLaunch() && p.changeDefault(Action::save, "2.03").isNotEmpty(),
                   "No saving before boot");
    p.session.request(directory, {}, "2.03", LoaderSession::RomLoad::Config);
    requireDefault(waitBoot(p).loaded && status(p).endsWith(" | Initialised Memory"), "Normal startup");
    inspectConfig(p, false, false);
    juce::MemoryBlock previous;
    p.getStateInformation(previous);
    p.prepareToPlay(48000, 512);
    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::programChange(16, 1), 0);
    for (int i = 0; i < 25; ++i)
        p.processBlock(audio, midi);
    p.masterGain.store(.42f);
    change(p, Action::save);
    const auto original = p.defaultInfo("2.03");
    requireDefault(original.enabled && original.savedAt > 0 && !p.defaultInfo("2.00").exists,
                   "Save enables this revision");
    inspectConfig(p, true, true, previews);
    p.masterGain.store(.71f);
    for (auto action : {Action::save, Action::clear, Action::restore})
        requireDefault(p.changeDefault(action, "2.03").isNotEmpty() &&
                           p.defaultInfo("2.03").savedAt == original.savedAt,
                       "Unconfirmed actions have no effect");
    const auto expect = [&](U110Processor& instance, float gain, const char* patch) {
        const auto view = waitBoot(instance);
        requireDefault(
            view.loaded && view.boot->lcd.row(0).find(patch) == 0 &&
                juce::approximatelyEqual(instance.session.projectSave(instance.masterGain).gain, gain),
            juce::String("Patch and gain readback: ") + view.message + " " +
                (view.boot ? view.boot->lcd.row(0) : ""));
    };
    auto au = create(box, Host::wrapperType_AudioUnit);
    expect(*au, .42f, "P-02:");
    requireDefault(status(*au).endsWith(" | Loaded User Default"), "User default status");
    inspectConfig(*au, true, true);
    startAudio(*au, audio, midi);
    au->masterGain.store(.35f);
    change(*au, Action::save, true);
    for (auto action : {Action::save, Action::clear, Action::restore}) {
        const auto stale = p.changeDefault(action, "2.03", true, &original);
        requireDefault(stale.contains("Another instance changed"), "Reject stale confirmation");
    }
    auto vst = create(box, Host::wrapperType_VST3);
    expect(*vst, .35f, "P-02:");
    startAudio(*vst, audio, midi);
    vst->masterGain.store(.55f);
    change(*vst, Action::save, true);
    auto standalone = create(box, Host::wrapperType_Standalone);
    expect(*standalone, .55f, "P-02:");
    requireDefault(juce::approximatelyEqual(p.masterGain.load(), .71f) &&
                       juce::approximatelyEqual(au->masterGain.load(), .35f),
                   "Instances stay independent");
    standalone->setStateInformation(previous.getData(), int(previous.getSize()));
    expect(*standalone, .75f, "P-01:");
    requireDefault(status(*standalone).contains("Loaded Previous state from "), "Resume date");
    juce::PropertySet settings;
    startAudio(*standalone,audio,midi);
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(standalone->createEditor());
        standalone->session.reportError("PRIVATE_ERROR /Users/example/ROM");
        standalone->nativeSysex.configure({}, "PRIVATE_PORT");
        dynamic_cast<juce::TextButton*>(editor->findChildWithID("menu.tools"))->onClick();
        const auto& report = dynamic_cast<U110Editor&>(*editor).diagnosticReport();
        requireDefault(report.contains("48000 Hz") && report.contains("Standalone") &&
                       report.contains("Late blocks") && report.contains("Safe pacing") &&
                       !report.contains("PRIVATE_") && !report.contains("/Users/") &&
                       !report.contains(box.root.getFullPathName()), "Diagnostics privacy and audio metadata");
    }
    requireDefault(standalone->saveResume(settings), "Healthy standalone saves resume");
    const auto originalResume = settings.getValue("filterState");
    requireDefault(originalResume.isNotEmpty() && !au->saveResume(settings), "DAW owns its own state");
    auto& ports = standalone->nativeSysex;
    const std::uint8_t frame[]{0xf0,0x7e,0xf7};
    requireDefault(ports.hostInput(frame,sizeof(frame)) && !standalone->saveResume(settings),
                   "Queued SysEx must block resume");
    ports.resetInput();
    const auto ticket = ports.interruption();
    ports.markInterrupted();
    requireDefault(ticket && !ports.acknowledge(ticket) && !standalone->saveResume(settings) &&
                   originalResume == settings.getValue("filterState"), "Interrupted resume and stale confirmation");
    for (int i=0;i<4;++i) standalone->processBlock(audio,midi);
    requireDefault(ports.acknowledge(ports.interruption()) && standalone->saveResume(settings),
                   "Reviewed state can be saved again");
    ports.setSettling(true);
    ports.resetInput();
    requireDefault(!standalone->saveResume(settings) && !ports.acknowledge(ports.interruption()),
                   "Reset during wire pacing cannot authorize a partial save");
    ports.setSettling(false);
    requireDefault(ports.acknowledge(ports.interruption()), "Acknowledge only after settling");
    requireDefault(p.setResumeOnLaunch(false), "Persist launch mode");
    requireDefault(!standalone->saveResume(settings), "Starting with defaults protects previous resume");
    auto fresh = create(box, Host::wrapperType_Standalone);
    fresh->setStateInformation(previous.getData(), int(previous.getSize()));
    expect(*fresh, .55f, "P-02:");
    auto named = box.root.getChildFile("My Sounds.filter");
    requireDefault(named.replaceWithData(previous.getData(), previous.getSize()),
                   "Save explicit state fixture");
    fresh->loadStateFile(named);
    expect(*fresh, .75f, "P-01:");
    requireDefault(status(*fresh).endsWith("Loaded Previous state from My Sounds.filter"),
                   "Explicit file status");
    juce::MemoryBlock project;
    u110::encodeProjectState(directory, "2.03", .24f, nullptr, project);
    au->setStateInformation(project.getData(), int(project.getSize()));
    expect(*au, .24f, "P-01:");
    requireDefault(status(*au).endsWith(" | Loaded Previous state"), "DAW state status");
    juce::MemoryBlock bad, roundTrip;
    u110::encodeProjectState(box.root.getFullPathName().toStdString(), "2.03", .13f, nullptr, bad);
    au->setStateInformation(bad.getData(), int(bad.getSize()));
    requireDefault(waitBoot(*au).failure == LoaderFailure::Restore, "Missing project ROMs");
    au->getStateInformation(roundTrip);
    requireDefault(bad == roundTrip, "Unresolved DAW state preserved");
    requireDefault(au->session.requestBoot(false), "Warm boot following unresolved restore");
    waitBoot(*au);
    au->getStateInformation(roundTrip);
    requireDefault(bad == roundTrip && au->session.unresolvedProject(),
                   "Warm boot preserves unresolved project");
    const auto completed = au->session.view().completed;
    au->session.requestPanic();
    au->processBlock(audio, midi);
    const auto timeout = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (au->session.view().completed == completed && std::chrono::steady_clock::now() < timeout)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    au->getStateInformation(roundTrip);
    requireDefault(au->session.view().completed != completed && bad == roundTrip,
                   "Panic preserves unresolved project");
    au->session.request(directory, {}, "2.03", LoaderSession::RomLoad::Config);
    expect(*au, .13f, "P-01:");
    requireDefault(!au->session.unresolvedProject(), "Relinking uses project memory instead of startup");
    const char broken[] = "malformed host state";
    au->setStateInformation(broken, int(sizeof broken));
    const auto discardRevision = au->session.editorRevision();
    au->session.reportError("A different error", LoaderFailure::SysEx);
    requireDefault(!au->session.discardUnresolved(discardRevision), "Stale discard rejected");
    au->getStateInformation(roundTrip);
    requireDefault(roundTrip == juce::MemoryBlock(broken, sizeof broken) && au->session.unresolvedProject(),
                   "A later error cannot discard malformed project bytes");
    au->setStateInformation(project.getData(), int(project.getSize()));
    expect(*au, .24f, "P-01:");
    requireDefault(!au->session.unresolvedProject(), "New host state clears recovery");
    change(p, Action::disable);
    auto blank = create(box, Host::wrapperType_VST3);
    expect(*blank, .75f, "P-01:");
    inspectConfig(*blank, true, true);
    const auto prior = p.defaultInfo("2.03");
    change(*blank, Action::restore, true);
    change(p, Action::save, true);
    requireDefault(!prior.matches(p.defaultInfo("2.03")), "Concurrent replacement changed the shared copy");
    change(p, Action::disable);
    expect(*blank, .55f, "P-02:");
    requireDefault(!p.defaultInfo("2.03").enabled, "Manual restore keeps mode");
    change(p, Action::enable);
    const auto file = UserDefault(box.config, "2.03").path();
    requireDefault(file.replaceWithText("damaged"), "Damage isolated fixture");
    requireDefault(blank->changeDefault(Action::restore, "2.03", true).isNotEmpty(),
                   "Invalid explicit restore rejected");
    expect(*blank, .55f, "P-02:");
    auto fallback = create(box, Host::wrapperType_AudioUnit);
    expect(*fallback, .75f, "P-01:");
    requireDefault(status(*fallback).contains("User default invalid"), "Invalid startup warning");
    inspectConfig(*fallback, false, true);
    change(p, Action::save, true);
    u110::ProjectState withCards;
    UserDefault store(box.config, "2.03");
    requireDefault(store.read("2.03", withCards).valid, "Read saved sound");
    auto changed = box.root.getChildFile("changed.rom");
    requireDefault(changed.replaceWithText("changed"), "Changed card fixture");
    withCards.cards[0] = {changed.getFullPathName().toStdString(), std::string(64, 'f'), 8, false};
    withCards.cards[3] = {box.root.getChildFile("absent.rom").getFullPathName().toStdString(),
                          std::string(64, 'e'), 9, false};
    requireDefault(store.write(withCards, true).isEmpty(), "Save unavailable card references");
    auto cards = create(box, Host::wrapperType_VST3);
    expect(*cards, .71f, "P-02:");
    requireDefault(cards->session.cardSlots() == withCards.cards &&
                       status(*cards).contains("PCM slot 4 unavailable"),
                   "Unavailable cards preserve external references");
    startAudio(*cards, audio, midi);
    u110::Bytes frames;
    for (int i = 0; i < 4096; ++i)
        frames.insert(frames.end(), {0xf0, 0xf7});
    requireDefault(cards->nativeSysex.replayFile(std::move(frames)) &&
                       cards->changeDefault(Action::save, "2.03", true).isNotEmpty(),
                   "Block save during SysEx");
    cards->nativeSysex.resetInput();
    // Exercise the final-packet window before and after RAM publication.
    auto single = create(box, Host::wrapperType_AudioUnit);
    requireDefault(waitBoot(*single).loaded, "Complete frame fixture booted");
    startAudio(*single, audio, midi);
    requireDefault(single->nativeSysex.replayFile({0xf0, 0x7d, 0xf7}), "Queue one complete frame");
    for (int i = 0; i < 500 && !single->nativeSysex.filePacketsDelivered(); ++i) {
        single->processBlock(audio, midi);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    requireDefault(single->nativeSysex.filePacketsDelivered() == 1 &&
                       single->nativeSysex.fileReplayActive() &&
                       single->changeDefault(Action::save, "2.03", true).isNotEmpty(),
                   "No snapshot on last dequeue");
    for (int i = 0; i < 32; ++i)
        single->processBlock(audio, midi);
    requireDefault(!single->nativeSysex.fileReplayActive(), "Final packet settles before saving");
    auto autosave = std::async(std::launch::async, [&] {
        for (int i = 0; i < 64; ++i) {
            juce::MemoryBlock bytes;
            single->getStateInformation(bytes);
            u110::ProjectState decoded;
            std::string error;
            if (!u110::decodeProjectState(bytes.getData(), int(bytes.getSize()), decoded, error))
                return false;
        }
        return true;
    });
    for (int i = 0; i < 6; ++i) {
        change(*single, Action::save, true);
        change(*single, Action::clear, true);
    }
    requireDefault(autosave.get(), "Concurrent autosave and default changes");
    change(*single, Action::save);
    std::vector<std::unique_ptr<U110Processor>> tracks;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 16; ++i)
        tracks.push_back(create(box, Host::wrapperType_VST3));
    for (auto& track : tracks)
        requireDefault(waitBoot(*track).loaded, "Concurrent project startup");
    std::cout << "16 overlapping startup requests: "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    const auto base = tracks.front()->session.projectSave(tracks.front()->masterGain);
    requireDefault(base.memory != nullptr, "No startup memory");
    std::array<juce::MemoryBlock, 16> snapshots;
    for (size_t i = 0; i < tracks.size(); ++i) {
        u110::PcmCardSlots savedSlots{};
        if (i % 4 == 1) {
            savedSlots[0].path = box.root.getChildFile("missing.rom").getFullPathName().toStdString();
            savedSlots[0].number = 8;
            savedSlots[0].sha256.assign(64, 'a');
        }
        const auto folder = i % 4 == 0 ? box.root.getChildFile("absent").getFullPathName().toStdString()
                                       : base.folder;
        u110::encodeProjectState(folder, base.firmware, float(i + 1) / 16, base.memory.get(), snapshots[i], 0, savedSlots);
        tracks[i]->setStateInformation(snapshots[i].getData(), int(snapshots[i].getSize()));
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        auto& track = *tracks[i];
        const auto result = waitBoot(track);
        juce::MemoryBlock saved;
        track.getStateInformation(saved);
        if (i % 4 == 0) {
            requireDefault(track.session.unresolvedProject() && snapshots[i] == saved, "Lost missing ROM state");
            requireDefault(track.session.request(base.folder, {}, {}, LoaderSession::RomLoad::Config),
                           "Could not retry missing folder");
        } else {
            requireDefault(result.loaded && !track.session.unresolvedProject(), "Concurrent restore failed");
            if (i % 4 == 1)
                requireDefault(!result.cards[0].mounted && result.cards[0].number == 8, "Lost missing PCM");
        }
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        auto& track = *tracks[i];
        requireDefault(waitBoot(track).loaded && !track.session.unresolvedProject() &&
                       juce::approximatelyEqual(track.session.projectSave(track.masterGain).gain, float(i+1)/16),
                       "Track gain crossed instances or relinking failed");
    }
    change(p, Action::clear, true);
    requireDefault(!p.defaultInfo("2.03").exists, "Clear saved copy");
    expect(*blank, .55f, "P-02:");
    std::cout
        << "PASS: native shared defaults, three wrapper types, host precedence, session and manual restore\n";
}
