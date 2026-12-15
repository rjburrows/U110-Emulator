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
    const bool host = wrapperType != wrapperType_Standalone;
    u110::ProjectState state;
    std::string error;
    LoaderSession::HostState original;
    if (host && data && size > 0 && size <= u110::projectStateLimit) {
        const auto* begin = static_cast<const std::uint8_t*>(data);
        original = std::make_shared<const u110::Bytes>(begin, begin + size);
    }
    if (!u110::decodeProjectState(data, size, state, error)) {
        if (host)
            session.rejectProject(error, std::move(original));
        else
            session.reportError("State restore failed: " + error, LoaderFailure::Restore);
        return;
    }
    if (!host) {
        if (startup && fileName.isEmpty() && state.savedAtMs == 0)
            state.savedAtMs = standaloneSettingsFile().getLastModificationTime().toMilliseconds();
    }
    std::optional<RestoreOrigin> origin;
    if (!state.romFolder.empty() || state.memory)
        origin = RestoreOrigin{host ? 0 : state.savedAtMs,
                               fileName.replaceCharacters("\r\n\t", "   ").toStdString()};
    if (!session.request(state.romFolder, state.memory, state.firmware, LoaderSession::RomLoad::Restore,
                         std::move(origin), std::move(state.cards), state.volume, original) &&
        host) {
        session.rejectProject("Invalid ROM location.", std::move(original));
    }
}
namespace u110 {
void loadStandaloneStateFile(juce::AudioProcessor&, const juce::File&);
void loadStandaloneStateFile(juce::AudioProcessor& processor, const juce::File& file) {
    // The standalone wrapper is built specifically for U110Processor.
    static_cast<U110Processor&>(processor).loadStateFile(file);
}
} // namespace u110
