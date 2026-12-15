#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ProjectState.h"
#include "playback_limits.h"
#include <chrono>
#include <cmath>
#include <cstdio>
std::int64_t U110Processor::millisecondsNow() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
namespace {
juce::File romConfigFile(const juce::String& manufacturer = JucePlugin_Manufacturer) {
    auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    directory = directory.getChildFile("Application Support");
#endif
    return directory.getChildFile(manufacturer).getChildFile("U-110 Emulator/rom-locations.xml");
}

std::function<bool()> prepareRomConfig(const juce::File& file, const std::string& folder,
                                       const std::string& firmware, bool replace) {
    if (!replace && file.existsAsFile())
        return [] { return true; };
    if (!file.getParentDirectory().createDirectory().wasOk())
        return {};
    juce::XmlElement xml("U110RomLocations");
    xml.setAttribute("version", 1);
    xml.setAttribute("firmware", juce::String(firmware));
    xml.setAttribute("folder", juce::String::fromUTF8(folder.c_str()));
    auto pending = std::make_shared<juce::TemporaryFile>(file);
    if (!xml.writeTo(pending->getFile()))
        return {};
    return [file, pending, replace] {
        const std::filesystem::path staged(pending->getFile().getFullPathName().toStdString());
        const std::filesystem::path target(file.getFullPathName().toStdString());
        std::error_code error;
        if (replace) {
            std::filesystem::rename(staged, target, error);
            return !error;
        }
#if JUCE_MAC
        if (::renamex_np(staged.c_str(), target.c_str(), RENAME_EXCL) == 0)
            return true;
#else
        std::filesystem::create_hard_link(staged, target, error);
        if (!error)
            return true;
#endif
        return file.existsAsFile();
    };
}

LoaderSession::WorkerHooks startupHooks(const juce::File& settings, LoaderSession::WorkerHooks hooks) {
    if (settings == juce::File{})
        return hooks;
    hooks.stageSettings = [settings](const std::string& folder, const std::string& firmware, bool replace) {
        return prepareRomConfig(settings, folder, firmware, replace);
    };
    hooks.readDefault = [settings](const std::string& revision) {
        u110::ProjectState sound;
        const auto info = u110::startup::UserDefault(settings, revision).read(revision, sound);
        LoaderSession::StartupSound result;
        result.problem = info.problem.toStdString();
        if (info.valid && info.enabled) {
            result.memory = std::move(sound.memory);
            result.cards = std::move(sound.cards);
            result.gain = sound.volume;
        }
        return result;
    };
    return hooks;
}

} // namespace
U110Processor::U110Processor(std::shared_ptr<MidiTransferBackend> backend, juce::File romConfig,
                             LoaderSession::WorkerHooks workerHooks)
    : AudioProcessor(BusesProperties()
                         .withOutput("Mix", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Multi Out 1 (dry)", juce::AudioChannelSet::mono(), false)
                         .withOutput("Multi Out 2 (dry)", juce::AudioChannelSet::mono(), false)
                         .withOutput("Multi Out 3 (dry)", juce::AudioChannelSet::mono(), false)
                         .withOutput("Multi Out 4 (dry)", juce::AudioChannelSet::mono(), false)
                         .withOutput("Multi Out 5 (dry)", juce::AudioChannelSet::mono(), false)
                         .withOutput("Multi Out 6 (dry)", juce::AudioChannelSet::mono(), false)),
      settingsFile(romConfig), session(&idleWake, {}, startupHooks(romConfig, std::move(workerHooks))),
      nativeSysex(midiActivity, std::move(backend), &idleWake), lastHostBlock(millisecondsNow()),
      idleWorker([this] { idleLoop(); }) {
    skipResume = wrapperType == wrapperType_Standalone && !resumeOnLaunch();
    auto savedConfig = romConfig;
    // Existing installations can still read the old location. Config saves
    // future changes through the callback bound to the current location.
    if (romConfig == romConfigFile() && !romConfig.exists())
        savedConfig = romConfigFile("RolandMIDI");
    if (savedConfig == juce::File{} || !savedConfig.exists())
        return;
    auto xml = savedConfig.existsAsFile() && savedConfig.getSize() <= 32768
                   ? juce::XmlDocument::parse(savedConfig)
                   : nullptr;
    const auto path = xml && xml->hasTagName("U110RomLocations") && xml->getIntAttribute("version") == 1
                          ? xml->getStringAttribute("folder")
                          : juce::String{};
    if (!juce::File::isAbsolutePath(path)) {
        session.reportError("Saved ROM folder is invalid. Choose a folder in Config.",
                            LoaderFailure::RomLoad);
        return;
    }
    session.request(path.toStdString(), {}, xml->getStringAttribute("firmware").toStdString(),
                    LoaderSession::RomLoad::Default);
}
U110Processor::~U110Processor() {
    stopIdle.store(true);
    idleWake.signal();
    idleWorker.join();
}
juce::AudioProcessorEditor* U110Processor::createEditor() {
    return new U110Editor(*this);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new U110Processor({}, romConfigFile());
}
