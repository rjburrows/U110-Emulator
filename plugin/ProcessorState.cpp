#include "ResumeState.h"
#include "PluginProcessor.h"
namespace {
juce::File standaloneSettingsFile() {
    // This is the settings file owned by JUCE's default standalone wrapper.
    juce::PropertiesFile::Options options;
    options.applicationName = JucePlugin_Name;
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
#if JUCE_LINUX || JUCE_BSD
    options.folderName = "~/.config";
#endif
    return options.getDefaultFile();
}

} // namespace
void U110Processor::getStateInformation(juce::MemoryBlock& dest) {
    const std::lock_guard lock(hostStateMutex);
    LoaderSession::HostState original;
    const auto saved = session.projectSave(masterGain, &original);
    if (original) {
        dest.replaceAll(original->data(), original->size());
        return;
    }
    const auto savedAt = wrapperType == wrapperType_Standalone ? juce::Time::currentTimeMillis() : 0;
    u110::encodeProjectState(saved.folder, saved.firmware, saved.gain, saved.memory.get(), dest, savedAt,
                             saved.cards);
}
void U110Processor::setStateInformation(const void* data, int size) {
    restoreState(data, size, {});
}

void U110Processor::loadStateFile(const juce::File& file) {
    juce::FileInputStream stream(file);
    const auto size = stream.getTotalLength();
    juce::MemoryBlock data;
    if (!stream.openedOk() || size <= 0 || size > u110::projectStateLimit ||
        stream.readIntoMemoryBlock(data, static_cast<juce::pointer_sized_int>(size)) != std::size_t(size)) {
        session.reportError("State restore failed: could not read " + file.getFileName().toStdString(),
                            LoaderFailure::Restore);
        return;
    }
    restoreState(data.getData(), int(data.getSize()), file.getFileName());
}

void U110Processor::restoreState(const void* data, int size, const juce::String& fileName) {
    const std::lock_guard lock(hostStateMutex);
    const bool startup = wrapperType == wrapperType_Standalone && firstStandaloneRestore.exchange(false);
    if (startup && fileName.isEmpty() && skipResume)
        return;
    // A manual import has its own source file. A failed automatic resume
    // must instead retain the original bytes, just like a DAW project.
    const bool preserve = wrapperType != wrapperType_Standalone || (startup && fileName.isEmpty());
    u110::ProjectState state;
    std::string error;
    LoaderSession::HostState original;
    if (preserve && data && size > 0 && size <= u110::projectStateLimit) {
        const auto* begin = static_cast<const std::uint8_t*>(data);
        original = std::make_shared<const u110::Bytes>(begin, begin + size);
    }
    if (!u110::decodeProjectState(data, size, state, error)) {
        if (preserve)
            session.rejectProject(error, std::move(original));
        else
            session.reportError("State restore failed: " + error, LoaderFailure::Restore);
        return;
    }
    if (wrapperType == wrapperType_Standalone) {
        if (startup && fileName.isEmpty() && state.savedAtMs == 0)
            state.savedAtMs = standaloneSettingsFile().getLastModificationTime().toMilliseconds();
    }
    std::optional<RestoreOrigin> origin;
    if (!state.romFolder.empty() || state.memory)
        origin = RestoreOrigin{wrapperType == wrapperType_Standalone ? state.savedAtMs : 0,
                               fileName.replaceCharacters("\r\n\t", "   ").toStdString()};
    if (!session.request(state.romFolder, state.memory, state.firmware, LoaderSession::RomLoad::Restore,
                         std::move(origin), std::move(state.cards), state.volume, original) &&
        preserve) {
        session.rejectProject("Invalid ROM location.", std::move(original));
    }
}
bool U110Processor::resumeEligible() {
    const auto state = session.editorStatus(false);
    if (wrapperType != wrapperType_Standalone || !resumeOnLaunch() || state.busy || !state.loaded ||
        state.unresolved || state.restoringState || session.audioFault() ||
        nativeSysex.inputFailed() || nativeSysex.interruption() || nativeSysex.inputInFlight())
        return false;
    for (const auto& card : session.cardSlots())
        if (!card.path.empty() && !card.mounted)
            return false;
    // Called only by the standalone settings writer. Wait for the current
    // slice instead of losing a healthy resume save to transient contention.
    const juce::ScopedLock lock(nativeLock);
    return !sysexRemaining && !replayTicket && !nativeSysex.inputInFlight();
}

bool U110Processor::saveResume(juce::PropertySet& settings) {
    const auto revision = session.editorRevision();
    const auto submitted = diagnostics.submitted.load();
    if (!resumeEligible())
        return false;
    juce::MemoryBlock data;
    getStateInformation(data);
    u110::ProjectState decoded;
    std::string error;
    if (!data.getSize() || data.getSize() > u110::projectStateLimit ||
        !u110::decodeProjectState(data.getData(), int(data.getSize()), decoded, error) || !decoded.memory)
        return false;
    const auto encoded = data.toBase64Encoding();
    if (encoded.isEmpty() || !resumeEligible() || revision != session.editorRevision() ||
        submitted != diagnostics.submitted.load())
        return false;
    settings.setValue("filterState", encoded);
    return true;
}

namespace u110 {
bool saveResume(juce::AudioProcessor& processor, juce::PropertySet& settings) {
    return static_cast<U110Processor&>(processor).saveResume(settings);
}
void restoreResume(juce::AudioProcessor& processor, const juce::String& encoded) {
    if (encoded.isEmpty())
        return;
    // JUCE allocates from the decimal prefix. Bound it before decoding.
    const auto prefix = encoded.upToFirstOccurrenceOf(".", false, false);
    const int size = prefix.getIntValue();
    juce::MemoryBlock data;
    if (size > 0 && size <= projectStateLimit && prefix == juce::String(size) &&
        encoded.length() == prefix.length() + 1 + (8 * size + 5) / 6 &&
        data.fromBase64Encoding(encoded) && data.toBase64Encoding() == encoded)
        processor.setStateInformation(data.getData(), size);
    else
        processor.setStateInformation(nullptr, 0);
}

void loadStandaloneStateFile(juce::AudioProcessor&, const juce::File&);
void loadStandaloneStateFile(juce::AudioProcessor& processor, const juce::File& file) {
    // The standalone wrapper is built specifically for U110Processor.
    static_cast<U110Processor&>(processor).loadStateFile(file);
}
} // namespace u110
