#pragma once
#include "probe.h"
#include "pcm_cards.h"
#include "NativeStateMailbox.h"
#include "WorkerWake.h"
#include <atomic>
#include <functional>
#include <optional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <variant>

namespace u110 {
struct NativeRoms;
}

struct RestoreOrigin {
    std::int64_t savedAtMs = 0;
    std::string detail;
    enum class Kind { Previous, UserDefault, InvalidDefault } kind = Kind::Previous;
};
struct CardChangeResult {
    enum class Status { None, Inserted, Removed, Duplicate, InvalidImage, Failed };
    Status status = Status::None;
    std::uint64_t ticket = 0;
    std::string detail;
    std::optional<unsigned> occupiedSlot;

    bool failed() const noexcept {
        return status == Status::Duplicate || status == Status::InvalidImage || status == Status::Failed;
    }
};

enum class LoaderFailure { None, Validation, RomLoad, Boot, Restore, SysEx, Card, SaveConfiguration };

struct RestoreGain {
    std::uint64_t generation = 0;
    float value = 0.75f;
};

struct LoaderView {
    bool busy = false, loaded = false;
    std::string referenceDirectory, activeDirectory;
    std::vector<std::string> firmwareVersions;
    std::string firmwareVersion;
    std::string message = "Choose the folder containing your U-110 firmware and four internal wave ROMs.";
    std::shared_ptr<const u110::ProbeResult> boot;
    std::shared_ptr<const u110::BatteryImage> bootMemory;
    std::shared_ptr<const u110::Bytes> exportData;
    std::uint64_t exportGeneration = 0;
    std::uint64_t memoryGeneration = 0;
    std::uint64_t generation = 0, completed = 0;
    std::optional<RestoreOrigin> previousState;
    bool restoringState = false;
    CardChangeResult cardChange;
    LoaderFailure failure = LoaderFailure::None;
    u110::PcmCardSlots cards;
};
// One worker owns ROM bytes. New requests replace the single pending request.
// Worker prepares the native engine; callback exclusively owns the prepared
// bounded native CPU/LP. Retired engines are destroyed by the worker.
enum class SysexFileAction {
    Load,
    Import,
    ExportPatch,
    ExportBank,
    ImportBytes,
    PreparePatch,
    PrepareBank,
    ColdBoot,
    WarmBoot,
    Restart,
    CardChange
};
class LoaderSession {
  public:
    enum class RomLoad { Instance, Default, Config, Restore, Relink, UserDefault };
    // Staging runs off the state lock. The returned operation commits the
    // staged file after the generation check.
    using PrepareRomFolderSave = std::function<std::function<bool()>(const std::string&, bool replace)>;
    struct StartupSound {
        std::shared_ptr<const u110::BatteryImage> memory;
        u110::PcmCardSlots cards;
        float gain = 0.75f;
        std::string problem;
    };
    struct WorkerHooks {
        using LoadRoms = std::function<std::shared_ptr<const u110::NativeRoms>(
            const std::string&, const std::string&, std::vector<std::string>&, std::string&)>;
        LoadRoms loadRoms;
        std::function<void()> beforeIdleResetPublish;
        std::function<StartupSound(const std::string&)> readDefault;
        std::function<std::function<bool()>(const std::string&, const std::string&, bool)> stageSettings;
    };
    explicit LoaderSession(WorkerWake* idle = nullptr, PrepareRomFolderSave saveFolder = {},
                           WorkerHooks hooks = {});
    ~LoaderSession();
    using HostState = std::shared_ptr<const u110::Bytes>;
    bool request(const std::string& directory, std::shared_ptr<const u110::BatteryImage> memory = {},
                 const std::string& firmwareVersion = {}, RomLoad source = RomLoad::Instance,
                 std::optional<RestoreOrigin> restoreOrigin = {}, u110::PcmCardSlots cards = {},
                 std::optional<float> restoreGain = {}, HostState hostState = {});
    std::uint64_t requestCard(unsigned slot, const std::string& path, const std::string& expectedHash = {});
    u110::PcmCardSlots cardSlots() const;
    bool requestSysexFile(const std::string& path, SysexFileAction);
    std::uint64_t requestSysexDump(bool bank);
    std::uint64_t requestSysexBytes(const u110::Bytes&);
    void cancelSysexTransfer(std::uint64_t generation);
    bool unresolvedProject() const;
    bool discardUnresolved(std::uint64_t expectedRevision);
    void rejectProject(const std::string&, HostState = {});
    void reportError(const std::string&, LoaderFailure = LoaderFailure::Validation);
    LoaderView view() const;
    struct EditorStatus {
        bool busy = false, loaded = false;
        std::uint64_t memoryGeneration = 0, completed = 0;
        std::shared_ptr<const u110::ProbeResult> boot;
        std::string message;
        std::optional<RestoreOrigin> previousState;
        bool restoringState = false;
        CardChangeResult cardChange;
        LoaderFailure failure = LoaderFailure::None;
        bool unresolved = false;
    };
    std::uint64_t editorRevision() const noexcept { return statusRevision.load(std::memory_order_acquire); }
    EditorStatus editorStatus(bool includeMessage) const;
    struct FirmwareSelection {
        std::string referenceDirectory, firmwareVersion;
        std::vector<std::string> firmwareVersions;
    };
    FirmwareSelection firmwareSelection() const;
    void beginAudioBlock(std::atomic<float>* masterGain = nullptr);
    struct ProjectSave {
        std::string folder, firmware;
        float gain;
        std::shared_ptr<const u110::BatteryImage> memory;
        u110::PcmCardSlots cards;
    };
    ProjectSave projectSave(const std::atomic<float>& gain, HostState* original = nullptr) const;
    void renderAudio(float*, float*, std::size_t, double, float, float* const* dryOutputs = nullptr,
                     bool* dryValid = nullptr);
    bool auditionAudio(bool);
    void midiAudio(const std::uint8_t*, std::size_t);
    bool sysexAudio(const std::uint8_t*, std::size_t) noexcept;
    std::uint64_t replayDeadline() const noexcept;
    bool replayPublished(std::uint64_t deadline) const noexcept;
    bool firmwareWorkPending() const noexcept;
    bool takeMidiOut(std::uint8_t&) noexcept;
    std::uint64_t audioGeneration() const noexcept;
    bool requestBoot(bool cold);
    void requestPanic() {
        panic.store(true, std::memory_order_release);
        if (idleWake)
            idleWake->signal();
    }
    void resetAudio(); // Host prepare, with exclusive audio ownership.
    void requestIdleReset() noexcept;
    void cancelIdleReset() noexcept { idleReset.store(0, std::memory_order_release); }
    bool idleResetInFlight() const noexcept {
        return idleReset.load(std::memory_order_acquire) && !readyIdleReset.load(std::memory_order_acquire);
    }
    bool warmRecoveryAttempted() const { return triedWarm.load(); }
    struct FaultDetails {
        std::array<char, 65> reason{}, operation{}, device{};
        std::uint16_t pc = 0, address = 0;
        std::uint64_t overruns = 0, disabledDrops = 0;
        int code = 0;
    };
    bool readFault(FaultDetails& out) const noexcept { return faultDetails.read(out); }
    int audioFault() const { return fault.load(std::memory_order_acquire); }
    void panelButton(unsigned button, bool down) noexcept;
    void cancelPanelButton(unsigned button) noexcept;
    void publishNativeState() noexcept;
    struct PanelState {
        u110::PanelFrame panel;
        std::uint64_t generation = 0;
    };
    struct MemoryState {
        u110::BatteryImage memory;
        std::uint64_t generation = 0;
    };
    bool nativePanel(PanelState& result) const noexcept { return livePanel.read(result); }
    bool nativeMemoryState(MemoryState& result) const noexcept { return liveMemory.read(result); }
    bool nativeState(NativeState&) const noexcept;
    bool acceptsIdleInput(std::uint64_t generation) const noexcept {
        return generation && !audioFault() && !muteUntilGeneration.load(std::memory_order_acquire);
    }
    bool hasReplacement() const noexcept {
        return ready.load(std::memory_order_acquire) || readyCards.load(std::memory_order_acquire) ||
               readyIdleReset.load(std::memory_order_acquire);
    }
    bool hasPanelWork() const noexcept {
        return panel.load(std::memory_order_relaxed) ||
               panic.load(std::memory_order_relaxed);
    }

  private:
    struct AudioSlot;
    std::atomic<AudioSlot*> ready{nullptr}, readyCards{nullptr}, retired{nullptr};
    AudioSlot* audio = nullptr; // callback-owned; reclaimed off the callback
    std::atomic<bool> panic{false};
    std::atomic<bool> nativeRestart{false};
    NativeStateMailbox<FaultDetails> faultDetails;
    std::atomic<int> fault{0};
    std::atomic<bool> triedWarm{false};
    double healthyAfterWarm = 0; // Audio owner only.
    std::atomic<std::uint64_t> muteUntilGeneration{0}, appliedGainGeneration{0};
    std::atomic<unsigned> panel{0};
    NativeStateMailbox<PanelState> livePanel;
    NativeStateMailbox<MemoryState> liveMemory;
    std::uint64_t publishedPanelGeneration = 0, publishedPanelRevision = 0;
    std::uint64_t publishedMemoryGeneration = 0, publishedMemoryRevision = 0;
    struct LoadJob {
        std::string directory, firmware;
        std::shared_ptr<const u110::BatteryImage> memory;
        RomLoad source;
        std::optional<RestoreOrigin> origin;
        std::optional<u110::PcmCardSlots> cards;
        std::optional<float> gain;
    };
    struct BootJob {
        bool cold;
    };
    struct CardJob {
        unsigned slot;
        bool relink;
        std::string path;
    };
    struct SysexJob {
        SysexFileAction action;
        std::string path;
        std::shared_ptr<const u110::Bytes> bytes;
    };
    struct Job {
        std::uint64_t generation;
        std::variant<std::shared_ptr<const LoadJob>, BootJob, CardJob, SysexJob> work;
    };
    std::optional<Job> pending;
    std::shared_ptr<const LoadJob> restoring, failedProject;
    // Original bytes belong to the restore ticket, never to editor actions.
    HostState originalHostState;
    bool rejectedProject = false;
    bool startupPending = false;
    bool unresolvedLocked() const { return rejectedProject || bool(failedProject); }
    void finishRestore(bool success);
    std::optional<RestoreGain> committedGain;
    std::uint64_t cancellableTransfer = 0;
    std::atomic<std::uint64_t> idleReset{0}, idleResetGeneration{0};
    std::uint64_t idleResetSequence = 0; // Audio owner only.
    std::atomic<AudioSlot*> readyIdleReset{nullptr};
    void prepareIdleReset(std::uint64_t, const std::shared_ptr<const u110::NativeRoms>&);
    std::uint64_t queueTransfer(SysexFileAction, std::shared_ptr<const u110::Bytes>);
    void retire(AudioSlot*) noexcept;
    void reclaim();
    void completeRestore(SysexFileAction action, const std::string& directory,
                         std::vector<std::string> versions, std::string selectedVersion,
                         const std::string& operationMessage, std::optional<RestoreOrigin> origin,
                         bool saveConfiguration, const std::function<bool()>& commitConfiguration);
    void run();
    void reportOperationFailure(SysexFileAction, RomLoad, const std::string&);
    void publishEngine(std::unique_ptr<AudioSlot>, std::shared_ptr<u110::ProbeResult>,
                       std::shared_ptr<const u110::BatteryImage>, std::uint64_t);
    mutable std::mutex mutex;
    WorkerWake wake;
    WorkerWake* idleWake;
    PrepareRomFolderSave prepareRomFolderSave;
    const WorkerHooks workerHooks;
    // Increment under mutex before changing editor-visible state. A reader
    // observing a new revision takes the same mutex to fetch its snapshot.
    std::atomic<std::uint64_t> statusRevision{1};
    void touchStatus() noexcept { statusRevision.fetch_add(1, std::memory_order_release); }
    LoaderView state;
    bool stopping = false;
    std::thread worker;
};
