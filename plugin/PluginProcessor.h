#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "LoaderSession.h"
#include "DeferredMidi.h"
#include "HostMidiStorage.h"
#include "TransportDiagnostics.h"
#include "UserDefault.h"
#include "NativeSysexPorts.h"
class U110Processor final : public juce::AudioProcessor {
    const juce::File settingsFile;
    bool skipResume = false;
    std::mutex hostStateMutex;
    WorkerWake idleWake; // Outlives both producers and the idle renderer.
  public:
    explicit U110Processor(std::shared_ptr<MidiTransferBackend> backend = {}, juce::File romConfig = {},
                           LoaderSession::WorkerHooks workerHooks = {});
    const juce::String getName() const override { return "U-110 Emulator"; }
    ~U110Processor() override;
    void prepareToPlay(double rate, int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 60.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Native U-110"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    enum class DefaultAction { save, enable, disable, restore, clear };
    u110::startup::DefaultInfo defaultInfo(const std::string&) const;
    juce::String changeDefault(DefaultAction, const std::string&, bool confirmed = false,
                               const u110::startup::DefaultInfo* expected = nullptr,
                               u110::startup::DefaultInfo* updated = nullptr);
    bool resumeOnLaunch() const;
    bool saveResume(juce::PropertySet&);
    bool setResumeOnLaunch(bool);
    void loadStateFile(const juce::File&);
    int lcdContrast() const;
    bool saveContrast(int);
    unsigned editorZoom = 100; // Message-thread view preference for this instance.
    MidiActivity midiActivity;
    LoaderSession session;
    NativeSysexPorts nativeSysex;
    std::atomic<float> masterGain{0.75f};
    void requestAudition() {
        audition.store(true);
        idleWake.signal();
    }
    std::atomic<bool> dryOutputsAvailable{false};
    TransportDiagnostics diagnostics;
    // Low byte counts mono auxiliaries, high byte counts stereo pairs.
    std::atomic<unsigned> auxiliaryLayout{0};

  private:
    bool resumeEligible();
    std::atomic<bool> audition{false};
    std::atomic<bool> firstStandaloneRestore{true};
    enum class RenderOwner { Host, IdleWorker };
    void restoreState(const void*, int, const juce::String& fileName);
    void clearTransport(std::uint64_t generation = 0);
    void resetFirmwareGeneration(std::uint64_t generation);
    void processNativeBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&, RenderOwner);
    friend struct ProcessorHandoverTest;
    static std::int64_t millisecondsNow() noexcept;
    void idleLoop();
    void deferHostInput(const juce::MidiBuffer&, int frames) noexcept;
    bool suppressHostSysEx(const juce::uint8*, int) const noexcept;
    void dispatchInput(const juce::uint8*, int);
    // Only the host callback writes this buffer. The idle worker never reads it.
    DeferredMidi deferredMidi;
    std::atomic<std::uint64_t> publishedGeneration{0};
    void startPendingSysEx();
    void advanceAudioTimers(int frames);
    void drainFirmwareMidi(juce::MidiBuffer* hostOutput, int samplePosition);
    juce::CriticalSection nativeLock; // Serializes firmware ownership with idle slices.
    double sampleRate = 48000;
    std::atomic<std::int64_t> hostIdleThresholdMs{250};
    bool resetBeforeIdle = false;    // Accessed with nativeLock.
    bool transferInProgress = false; // Accessed with nativeLock.
    int auditionRemaining = 0;
    int sysexRemaining = 0;
    std::uint64_t replayTicket = 0, replayDeadline = 0;
    std::atomic<unsigned> dryLayout{0};
    void processorLayoutsChanged() override;
    std::uint64_t sysexGeneration = 0;
    static constexpr unsigned hostFrameCapacity = u110::packetQueueCapacity;
    HostMidiStorage outputStorage;
    std::array<NativeSysexPorts::Frame, hostFrameCapacity> pendingOutput;
    std::array<float*, 6> dryBusPointers(juce::AudioBuffer<float>&, std::array<float*, 6>& stereoRight) const;
    unsigned hostFrameCount = 0, backlogCount = 0;
    std::atomic<std::int64_t> lastHostBlock{0};
    std::atomic<bool> stopIdle{false}, hostWaiting{false};
    std::thread idleWorker;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(U110Processor)
};
