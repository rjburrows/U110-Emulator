#include "PluginProcessor.h"

int U110Processor::lcdContrast() const {
    if (settingsFile != juce::File{}) {
        const auto file = settingsFile.getSiblingFile("lcd-contrast.txt");
        if (file.getSize() <= 3) {
            const auto text = file.loadFileAsString();
            const int value = text.getIntValue();
            if (value >= 50 && value <= 100 && juce::String(value) == text)
                return value;
        }
    }
    return 90;
}

bool U110Processor::saveContrast(int value) {
    if (value < 50 || value > 100 || settingsFile == juce::File{})
        return false;
    return settingsFile.getParentDirectory().createDirectory().wasOk() &&
           settingsFile.getSiblingFile("lcd-contrast.txt").replaceWithText(juce::String(value));
}

bool U110Processor::resumeOnLaunch() const {
    return settingsFile == juce::File{} || !settingsFile.getSiblingFile("start-with-default").existsAsFile();
}
bool U110Processor::setResumeOnLaunch(bool resume) {
    if (wrapperType != wrapperType_Standalone || settingsFile == juce::File{})
        return false;
    const auto marker = settingsFile.getSiblingFile("start-with-default");
    return resume ? marker.deleteFile() : marker.create().wasOk();
}
u110::startup::DefaultInfo U110Processor::defaultInfo(const std::string& revision) const {
    u110::ProjectState sound;
    return u110::startup::UserDefault(settingsFile, revision).read(revision, sound);
}
juce::String U110Processor::changeDefault(DefaultAction action, const std::string& revision, bool confirmed,
                                          const u110::startup::DefaultInfo* expected,
                                          u110::startup::DefaultInfo* updated) {
    using Action = DefaultAction;
    const u110::startup::UserDefault store(settingsFile, revision);
    const auto& file = store.path();
    if (file == juce::File{})
        return "Choose a ROM folder and firmware first.";
    static std::mutex writers;
    std::unique_lock local(writers, std::try_to_lock);
    juce::InterProcessLock process("U110StartupDefault");
    if (!local || !process.enter(0))
        return "Another instance is changing the default. Try again.";
    const juce::ScopeGuard release{[&] { process.exit(); }};
    const auto view = session.view();
    if (view.busy || view.restoringState || view.firmwareVersion != revision)
        return "Wait for the selected firmware to finish loading.";
    u110::ProjectState sound;
    const bool needsSound = action != Action::clear && action != Action::save;
    const auto info = needsSound ? store.read(revision, sound)
                      : expected ? store.identity()
                                 : u110::startup::DefaultInfo{};
    if (expected && !expected->matches(info))
        return "Another instance changed the default. Review the updated details and try again.";
    if (needsSound && !info.valid)
        return info.exists ? info.problem : "No user default saved for this firmware.";
    if (action == Action::clear) {
        if (!confirmed)
            return "Confirm clearing the user default.";
        if (!file.deleteFile())
            return "Could not clear the default. Check folder permissions.";
        if (updated)
            *updated = {};
        return {};
    }
    if (action == Action::enable || action == Action::disable)
        return store.write(sound, action == Action::enable, updated);
    if (!view.loaded || !view.bootMemory || session.audioFault() || nativeSysex.fileReplayActive() ||
        view.failure == LoaderFailure::Restore || session.unresolvedProject())
        return "Wait for U-110 Ready and any SysEx transfer to finish.";
    if (action == Action::restore) {
        if (!confirmed)
            return "Confirm restoring the user default.";
        // The worker receives the exact verified snapshot the user confirmed.
        if (!session.request(
                view.activeDirectory, sound.memory, revision, LoaderSession::RomLoad::UserDefault,
                RestoreOrigin{0, {}, RestoreOrigin::Kind::UserDefault}, std::move(sound.cards), sound.volume))
            return "Could not restore the user default.";
        if (updated)
            *updated = info;
        return {};
    }
    if (file.exists() && !confirmed)
        return "Confirm replacing the user default.";
    const auto saved = session.projectSave(masterGain);
    const auto after = session.view();
    if (!saved.memory || saved.firmware != revision || after.busy || after.generation != view.generation ||
        session.unresolvedProject() || after.failure == LoaderFailure::Restore ||
        nativeSysex.fileReplayActive())
        return "Instrument changed. Try again.";
    sound.memory = saved.memory;
    sound.volume = saved.gain;
    sound.firmware = revision;
    sound.cards = saved.cards;
    sound.savedAtMs = juce::Time::currentTimeMillis();
    return store.write(sound, true, updated);
}
