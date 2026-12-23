#include "PluginProcessor.h"
#include "ResumeState.h"
#include <stdexcept>

void testStateCompatibility(const char*);

namespace {
using namespace u110;
using Processor = juce::AudioProcessor;
#if JUCE_WINDOWS
constexpr bool windowsPaths = true;
#else
constexpr bool windowsPaths = false;
#endif

void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

juce::MemoryBlock fixture(const juce::File& folder, const char* name) {
    juce::MemoryOutputStream stream;
    const auto encoded = folder.getChildFile(name).loadFileAsString().trim();
    require(encoded.isNotEmpty() && juce::Base64::convertFromBase64(stream, encoded), name);
    return stream.getMemoryBlock();
}

ProjectState decode(const juce::MemoryBlock& data) {
    ProjectState state;
    std::string error;
    if (!decodeProjectState(data.getData(), int(data.getSize()), state, error))
        throw std::runtime_error(error);
    return state;
}

void verify(const ProjectState& state, int schema, bool userDefault = false) {
    require(juce::exactlyEqual(state.volume, schema == 4 ? .75f : .375f), "Saved volume changed");
    require(state.firmware == (schema == 4 ? "" : schema == 5 ? "2.00" : "2.03"), "Firmware changed");
    require(state.savedAtMs == (schema == 6 ? 1700000000123LL : 0), "Timestamp changed");
    require(state.romFolder == ((schema == 5 || (schema == 6 && !userDefault)) ? "/U110-Missing" : ""),
            "ROM folder changed");
    require(bool(state.memory) == (schema != 4), "Missing or unexpected patch RAM");
    if (state.memory)
        for (size_t i = 0; i < state.memory->backup.size(); ++i)
            require(state.memory->backup[i] == uint8_t(i * 7 + 3) &&
                    state.memory->external[i] == uint8_t(i * 11 + 5), "Patch RAM changed");
    for (size_t i = 0; i < state.cards.size(); ++i) {
        const auto& card = state.cards[i];
        if (schema == 7 && i == 2)
            require(card.number == 8 && card.sha256 == std::string(64, 'a') &&
                    card.path == (windowsPaths ? "Z:/U110-Missing/Card.rom" : "/U110-Missing/Card.rom"),
                    "Missing card reference changed");
        else
            require(card.path.empty(), "Unexpected card assignment");
    }
}

void roundTrip(const juce::MemoryBlock& data, int schema) {
    const auto state = decode(data);
    verify(state, schema);
    juce::MemoryBlock saved;
    encodeProjectState(state.romFolder, state.firmware, state.volume, state.memory.get(), saved,
                       state.savedAtMs, state.cards);
    const auto xml = Processor::getXmlFromBinary(saved.getData(), int(saved.getSize()));
    require(xml && xml->getIntAttribute("schema") == schema, "Unnecessary schema upgrade");
    verify(decode(saved), schema);
}

void legacySchemas() {
    for (int version = 1; version <= 3; ++version) {
        juce::XmlElement xml("U110LoaderState");
        xml.setAttribute("schema", version);
        xml.setAttribute("romFolder", "");
        if (version >= 2)
            xml.setAttribute("volume", .25);
        if (version == 3)
            xml.setAttribute("engine", "piano");
        juce::MemoryBlock data;
        Processor::copyXmlToBinary(xml, data);
        const auto state = decode(data);
        require(juce::exactlyEqual(state.volume, version == 1 ? .75f : .25f) && !state.memory &&
                state.firmware.empty() && !state.savedAtMs, "Legacy defaults changed");
        encodeProjectState({}, {}, state.volume, nullptr, data);
        require(juce::exactlyEqual(decode(data).volume, state.volume), "Migration lost volume");
    }
}

void defaultEnvelope(const juce::MemoryBlock& bytes) {
    juce::TemporaryFile temp;
    const auto dir = temp.getFile();
    const juce::ScopeGuard cleanup{[&] { dir.deleteRecursively(); }};
    startup::UserDefault store(dir.getChildFile("settings.xml"), "2.03");
    require(store.path().getParentDirectory().createDirectory().wasOk() &&
            store.path().replaceWithData(bytes.getData(), bytes.getSize()), "Cannot stage default");
    ProjectState state;
    require(store.read("2.03", state).enabled, "Historical default rejected");
    verify(state, 6, true);
    require(store.write(state, true).isEmpty(), "Cannot save default");
    ProjectState restored;
    require(store.read("2.03", restored).enabled, "Cannot reload default");
    verify(restored, 6, true);
}

std::unique_ptr<U110Processor> makeProcessor(Processor::WrapperType type) {
    Processor::setTypeOfNextNewPlugin(type);
    const juce::ScopeGuard reset{[] { Processor::setTypeOfNextNewPlugin(Processor::wrapperType_Undefined); }};
    return std::make_unique<U110Processor>();
}

void identity(Processor::WrapperType type) {
    static_assert(JucePlugin_ManufacturerCode == 0x526d6964 && JucePlugin_PluginCode == 0x556f6e65);
    const auto p = makeProcessor(type);
    require(p->getParameters().isEmpty(), "Review automation IDs against the public parameter baseline");
    require(p->getBusCount(true) == 0 && p->getBusCount(false) == 7, "Audio bus count changed");
    auto layout = p->getBusesLayout();
    require(layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() &&
            p->getBus(false, 0)->getName() == "Mix" && p->isBusesLayoutSupported(layout), "Mix changed");
    for (int i = 1; i < 7; ++i) {
        require(layout.outputBuses[i].isDisabled() &&
                p->getBus(false, i)->getName() == "Multi Out " + juce::String(i) + " (dry)", "Dry bus changed");
        layout.outputBuses.set(i, juce::AudioChannelSet::mono());
        require(p->isBusesLayoutSupported(layout), "Mono output rejected");
    }
    if (type == Processor::wrapperType_AudioUnit)
        for (int i = 1; i < 7; ++i) {
            layout.outputBuses.set(i, juce::AudioChannelSet::stereo());
            require(p->isBusesLayoutSupported(layout), "Logic stereo aux rejected");
        }
}

void waitForRestore(U110Processor& processor) {
    for (int i = 0; i < 500 && processor.session.view().busy; ++i)
        juce::Thread::sleep(10);
    require(!processor.session.view().busy, "Restore timed out");
}

void recovery(const juce::MemoryBlock& bank) {
    for (const int length : {1, 7, 10, 128, int(bank.getSize() / 2), projectStateLimit + 1}) {
        auto previous = decode(bank);
        std::string problem;
        juce::MemoryBlock mutated(bank);
        mutated.setSize(size_t(length), true);
        require(!decodeProjectState(mutated.getData(), length, previous, problem) && !problem.empty(),
                "Malformed project accepted");
        verify(previous, 5);
    }
    auto xml = Processor::getXmlFromBinary(bank.getData(), int(bank.getSize()));
    juce::MemoryBlock future;
    xml->setAttribute("schema", 99);
    Processor::copyXmlToBinary(*xml, future);
    for (auto type : {Processor::wrapperType_Standalone, Processor::wrapperType_VST3,
                      Processor::wrapperType_AudioUnit}) {
        const auto p = makeProcessor(type);
        if (type == Processor::wrapperType_Standalone)
            restoreResume(*p, future.toBase64Encoding());
        else
            p->setStateInformation(future.getData(), int(future.getSize()));
        juce::MemoryBlock saved;
        p->getStateInformation(saved);
        require(saved == future && p->session.unresolvedProject(), "Future state overwritten");
        const auto stale = p->session.editorRevision();
        p->session.rejectProject("Newer recovery request", {});
        require(!p->session.discardUnresolved(stale), "Delayed discard accepted a newer recovery");
        require(p->session.discardUnresolved(p->session.editorRevision()) && !p->session.unresolvedProject(),
                "Explicit discard failed");
    }
    // Reject damaged or renamed fields transactionally, even when the
    // attribute count has not changed.
    xml->setAttribute("schema", 5);
    for (const auto* field : {"patchSha256", "patchRam"}) {
        auto broken = *xml;
        broken.removeAttribute(field);
        broken.setAttribute("unknown", "");
        juce::MemoryBlock input;
        Processor::copyXmlToBinary(broken, input);
        auto previous = decode(bank);
        std::string error;
        require(!decodeProjectState(input.getData(), int(input.getSize()), previous, error) &&
                !error.empty(), "Unknown attribute accepted");
        verify(previous, 5);
    }
    xml->setAttribute("patchSha256", juce::String::repeatedString("0", 64));
    juce::MemoryBlock corrupt;
    Processor::copyXmlToBinary(*xml, corrupt);
    const auto standalone = makeProcessor(Processor::wrapperType_Standalone);
    restoreResume(*standalone, corrupt.toBase64Encoding());
    require(standalone->session.unresolvedProject(), "Bad RAM checksum accepted");
    const auto empty = makeProcessor(Processor::wrapperType_Standalone);
    restoreResume(*empty, {});
    require(!empty->session.unresolvedProject(), "Clean start blocked");
    juce::PropertySet settings;
    settings.setValue("filterState", "previous");
    require(!empty->saveResume(settings) && settings.getValue("filterState") == "previous",
            "Unavailable firmware overwrote previous session");
    for (const auto* invalid : {"999999999.A", "-1.A", "12.A", "bad"}) {
        const auto p = makeProcessor(Processor::wrapperType_Standalone);
        restoreResume(*p, invalid);
        require(p->session.unresolvedProject(), "Damaged resume settings would be overwritten");
    }
    const auto p = makeProcessor(Processor::wrapperType_Standalone);
    restoreResume(*p, bank.toBase64Encoding());
    waitForRestore(*p);
    juce::MemoryBlock saved;
    p->getStateInformation(saved);
    require(p->session.unresolvedProject() && saved == bank, "Missing ROM lost resume data");

    // A valid replacement clears recovery. A subsequent failed manual import
    // must leave the replacement usable, including its non-default volume.
    juce::MemoryBlock replacement;
    encodeProjectState({}, {}, .125f, nullptr, replacement);
    p->setStateInformation(replacement.getData(), int(replacement.getSize()));
    waitForRestore(*p);
    require(!p->session.unresolvedProject(), "Valid replacement did not clear recovery");
    juce::TemporaryFile manual;
    require(manual.getFile().replaceWithData(corrupt.getData(), corrupt.getSize()), "Cannot stage import");
    p->loadStateFile(manual.getFile());
    p->getStateInformation(saved);
    require(!p->session.unresolvedProject() && juce::exactlyEqual(decode(saved).volume, .125f),
            "Manual import failure replaced current state");

    const auto valid = makeProcessor(Processor::wrapperType_Standalone);
    restoreResume(*valid, saved.toBase64Encoding());
    waitForRestore(*valid);
    juce::MemoryBlock resumed;
    valid->getStateInformation(resumed);
    require(!valid->session.unresolvedProject() && juce::exactlyEqual(decode(resumed).volume, .125f),
            "Automatic resume lost saved volume");
}
} // namespace

void testStateCompatibility(const char* path) {
    const juce::File folder{juce::String::fromUTF8(path)};
    legacySchemas();
    roundTrip(fixture(folder, "empty.txt"), 4);
    const auto bank = fixture(folder, "bank.txt");
    roundTrip(bank, 5);
    roundTrip(fixture(folder, "resume.txt"), 6);
    roundTrip(fixture(folder, windowsPaths ? "card-win.txt" : "card-mac.txt"), 7);
    defaultEnvelope(fixture(folder, "default.txt"));
    identity(Processor::wrapperType_VST3);
    identity(Processor::wrapperType_AudioUnit);
    recovery(bank);
}
