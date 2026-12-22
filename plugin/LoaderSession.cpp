#include "LoaderSession.h"
#include "StateLimits.h"
#include "machine.h"
#include "native_engine.h"
#include "sysex.h"
#include <algorithm>
#include <fstream>
#include <cstdio>
#include <cctype>
#include <chrono>
#include "rom_catalog.h"
#include <filesystem>
#include <utility>
#include <map>
#include <cerrno>
namespace {
struct WaveMaps {
    u110::Bytes raw, decoded;
};

std::shared_ptr<const u110::NativeRoms> loadNativeRoms(const std::string& directory,
                                                       const std::string& requestedVersion,
                                                       std::vector<std::string>& versions,
                                                       std::string& selectedVersion) {
    // Share verification for overlapping requests to the same folder and
    // revision. Later requests always rescan metadata, including inode/ctime.
    struct Discovery {
        std::mutex mutex;
        std::chrono::steady_clock::time_point checked{};
        std::vector<u110::RomCandidate> candidates;
        std::vector<std::string> versions;
        std::string selectedVersion;
        std::weak_ptr<const u110::NativeRoms> roms;
    };
    static std::mutex indexMutex;
    static std::map<std::pair<std::string, std::string>, std::shared_ptr<Discovery>> index;
    const auto arrival = std::chrono::steady_clock::now();
    std::shared_ptr<Discovery> entry;
    {
        const std::lock_guard lock(indexMutex);
        const auto key = std::make_pair(directory, requestedVersion);
        const auto found = index.find(key);
        if (found != index.end())
            entry = found->second;
        else {
            constexpr std::size_t capacity = 16;
            if (index.size() >= capacity) {
                const auto unused = std::find_if(index.begin(), index.end(), [](const auto& pair) {
                    return pair.second.use_count() == 1;
                });
                if (unused != index.end())
                    index.erase(unused);
            }
            entry = std::make_shared<Discovery>();
            if (index.size() < capacity)
                index.emplace(key, entry);
        }
    }
    const std::lock_guard folderLock(entry->mutex);
    auto cached = entry->roms.lock();
    auto reuse = [&] {
        versions = entry->versions;
        selectedVersion = entry->selectedVersion;
        return cached;
    };
    if (cached && arrival < entry->checked)
        return reuse();
    const auto scanStart = std::chrono::steady_clock::now();
    const auto candidates = u110::scanRomCandidates(directory);
    if (cached && entry->candidates == candidates) {
        entry->checked = scanStart;
        return reuse();
    }
    auto specs = u110::catalog();
    specs.front().allowAliases = true;
    specs.push_back(u110::firmware200());
    auto images = u110::findRomImages(candidates, specs);
    const auto find = [&](const std::string& id) {
        return std::find_if(images.begin(), images.end(),
                            [&](const auto& image) { return image.spec.id == id; });
    };
    const auto latest = find("firmware"), earlier = find("firmware-2.00");
    versions.clear();
    if (earlier != images.end())
        versions.emplace_back("2.00");
    if (latest != images.end())
        versions.emplace_back("2.03");
    if (versions.empty())
        throw std::runtime_error("Missing required ROM firmware (expected " + specs.front().filename +
                                 " or " + specs.back().filename + ")");
    selectedVersion = requestedVersion.empty() ? versions.back() : requestedVersion;
    if (std::find(versions.begin(), versions.end(), selectedVersion) == versions.end())
        throw std::runtime_error("U-110 firmware " + selectedVersion +
                                 " is missing from the selected ROM folder.");
    std::vector<u110::Bytes> waves;
    for (unsigned i = 1; i <= 4; ++i) {
        const auto wave = find(specs[i].id);
        if (wave == images.end())
            throw std::runtime_error("Missing required ROM " + specs[i].id + " (expected " +
                                     specs[i].filename + ")");
        waves.push_back(std::move(wave->bytes));
    }
    auto roms = std::make_shared<u110::NativeRoms>();
    // All accepted firmware revisions use the same four ordered, hash-pinned waves.
    static std::mutex waveCacheMutex;
    static std::weak_ptr<const WaveMaps> waveCache;
    static std::array<std::weak_ptr<const u110::Bytes>, 2> firmwareCache;
    {
        const std::lock_guard<std::mutex> lock(waveCacheMutex);
        const bool useLatest = selectedVersion == "2.03";
        auto& cachedFirmware = firmwareCache[useLatest ? 1 : 0];
        roms->firmware = cachedFirmware.lock();
        if (!roms->firmware) {
            roms->firmware =
                std::make_shared<const u110::Bytes>(std::move((useLatest ? latest : earlier)->bytes));
            cachedFirmware = roms->firmware;
        }
        auto maps = waveCache.lock();
        if (!maps) {
            auto raw = u110::assembleWaves(waves);
            auto decoded = u110::decodeWaveMap(raw);
            maps = std::make_shared<const WaveMaps>(WaveMaps{std::move(raw), std::move(decoded)});
            waveCache = maps;
        }
        roms->waves = std::shared_ptr<const u110::Bytes>(maps, &maps->raw);
        roms->decodedWaves = std::shared_ptr<const u110::Bytes>(maps, &maps->decoded);
    }
    // If files changed while they were read, keep this verified result local.
    const auto verified = std::chrono::steady_clock::now();
    if (u110::scanRomCandidates(directory) == candidates) {
        entry->roms.reset();
        entry->candidates = candidates;
        entry->versions = versions;
        entry->selectedVersion = selectedVersion;
        entry->checked = verified;
        entry->roms = roms;
    }
    return roms;
}

using u110::PcmCardImages;

struct CardChangeError : std::runtime_error {
    CardChangeError(CardChangeResult::Status status, std::string detail,
                    std::optional<unsigned> occupiedSlot = {})
        : std::runtime_error(detail), status(status), occupiedSlot(occupiedSlot) {}
    CardChangeResult::Status status;
    std::optional<unsigned> occupiedSlot;
};

PcmCardImages prepareCards(u110::PcmCardSlots& desired, const u110::PcmCardSlots& active,
                           const PcmCardImages& cached, std::optional<unsigned> changed) {
    PcmCardImages images;
    for (unsigned slot = 0; slot < desired.size(); ++slot) {
        auto& card = desired[slot];
        if (card.path.empty())
            continue;
        if (card.path == active[slot].path && card.sha256 == active[slot].sha256 && cached[slot]) {
            card.reversedPages = active[slot].reversedPages;
            card.mounted = true;
            images[slot] = cached[slot];
            continue;
        }
        card.mounted = false;
        try {
            images[slot] = std::make_shared<const u110::Bytes>(u110::readPcmCard(card));
        } catch (const std::runtime_error& e) {
            if (changed == slot)
                throw CardChangeError(CardChangeResult::Status::InvalidImage,
                                      "Slot " + std::to_string(slot + 1) + ": " + e.what());
        }
    }
    if (changed && images[*changed]) {
        for (unsigned slot = 0; slot < desired.size(); ++slot)
            if (u110::mediaConflict(desired[slot], desired[*changed]))
                throw CardChangeError(CardChangeResult::Status::Duplicate,
                                      "SN-U110-01 and SN-SPLA-01 both use Tone Media 01. Remove the card in slot " +
                                          std::to_string(slot + 1) + " first.", slot);
            else if (slot != *changed && desired[slot].sha256 == desired[*changed].sha256)
                throw CardChangeError(CardChangeResult::Status::Duplicate,
                                      "This PCM card image is already assigned to slot " +
                                          std::to_string(slot + 1) + ".",
                                      slot);
    }
    // States written before duplicate validation may list one card twice.
    // Retain its first slot and clear subsequent assignments.
    for (unsigned slot = 0; slot < desired.size(); ++slot) {
        if (desired[slot].sha256.empty())
            continue;
        for (unsigned previous = 0; previous < slot; ++previous) {
            if (!u110::mediaConflict(desired[slot], desired[previous]) && desired[slot].sha256 != desired[previous].sha256)
                continue;
            desired[slot] = {};
            images[slot].reset();
            break;
        }
    }
    return images;
}

u110::Bytes readSysex(const std::string& path) {
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("Choose a regular .syx file");
    const auto size = std::filesystem::file_size(path);
    if (!size || size > 65536)
        throw std::runtime_error("SysEx file must contain 1–65536 bytes");
    u110::Bytes bytes(size);
    std::ifstream stream(path, std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(size)) ||
        stream.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Cannot read complete SysEx file");
    return bytes;
}
class StagedSysex {
  public:
    explicit StagedSysex(const std::string& path) : destination(path) {}
    ~StagedSysex() {
        if (stagingDirectory.empty())
            return;
        std::error_code ignored;
        std::filesystem::remove(stagingDirectory / "export", ignored);
        std::filesystem::remove(stagingDirectory, ignored);
    }
    void write(const u110::Bytes& bytes) {
        static std::atomic<unsigned> nextId{0};
        for (unsigned attempt = 0; attempt < 32; ++attempt) {
            const auto suffix = nextId.fetch_add(1, std::memory_order_relaxed);
            const auto candidate = destination.parent_path() / (".u110-export-" + std::to_string(suffix));
            if (std::filesystem::create_directory(candidate)) {
                stagingDirectory = candidate;
                break;
            }
        }
        if (stagingDirectory.empty())
            throw std::runtime_error("Cannot stage SysEx export");
        stagedFile = stagingDirectory / "export";
        std::ofstream stream(stagedFile, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        stream.close();
        if (!stream)
            throw std::runtime_error("Cannot write complete SysEx export");
    }
    std::error_code commit() const {
#if defined(__APPLE__)
        if (::renamex_np(stagedFile.c_str(), destination.c_str(), RENAME_EXCL) == 0)
            return {};
        return {errno, std::generic_category()};
#else
        std::error_code error;
        std::filesystem::create_hard_link(stagedFile, destination, error);
        return error;
#endif
    }

  private:
    std::filesystem::path destination, stagingDirectory, stagedFile;
};
} // namespace
struct LoaderSession::AudioSlot {
    std::unique_ptr<u110::NativeEngine> native;
    std::shared_ptr<const u110::NativeRoms> cardRoms;
    std::optional<RestoreGain> restoredGain;
    std::uint64_t generation = 0;
    std::uint64_t idleResetTicket = 0;
    AudioSlot* next = nullptr;
};
void LoaderSession::reclaim() {
    auto* list = retired.exchange(nullptr, std::memory_order_acq_rel);
    while (list) {
        auto* next = list->next;
        delete list;
        list = next;
    }
}
void LoaderSession::retire(AudioSlot* old) noexcept {
    if (!old)
        return;
    old->next = retired.load(std::memory_order_relaxed);
    while (!retired.compare_exchange_weak(old->next, old, std::memory_order_release,
                                          std::memory_order_relaxed)) {
    }
    wake.signal();
}
void LoaderSession::beginAudioBlock(std::atomic<float>* masterGain) {
    // A slot update may already be queued for a newly prepared engine.
    // Consume its packet first so the subsequent exchange observes that engine.
    auto* cardUpdate = readyCards.exchange(nullptr, std::memory_order_acq_rel);
    if (auto* next = ready.exchange(nullptr, std::memory_order_acq_rel)) {
        auto* old = audio;
        audio = next;
        healthyAfterWarm = 0;
        if (masterGain && next->restoredGain &&
            next->restoredGain->generation > appliedGainGeneration.load(std::memory_order_relaxed)) {
            masterGain->store(next->restoredGain->value, std::memory_order_relaxed);
            appliedGainGeneration.store(next->restoredGain->generation, std::memory_order_release);
        }
        fault.store(0, std::memory_order_relaxed);
        const auto mute = muteUntilGeneration.load(std::memory_order_acquire);
        if (mute && audio->generation >= mute)
            muteUntilGeneration.store(0, std::memory_order_release);
        retire(old);
    }
    if (auto* next = readyIdleReset.load(std::memory_order_relaxed)
                         ? readyIdleReset.exchange(nullptr, std::memory_order_acq_rel)
                         : nullptr) {
        auto ticket = next->idleResetTicket;
        if (idleReset.compare_exchange_strong(ticket, 0, std::memory_order_acq_rel) && audio &&
            audio->generation == next->generation && !muteUntilGeneration.load()) {
            auto* old = audio;
            audio = next;
            publishedMemoryGeneration = publishedPanelGeneration = 0;
            fault.store(0, std::memory_order_relaxed);
            retire(old);
        } else {
            retire(next);
        }
    }
    if (cardUpdate) {
        if (audio && audio->native && audio->generation == cardUpdate->generation)
            audio->native->changeCardRoms(cardUpdate->cardRoms);
        retire(cardUpdate);
    }
    if (panic.exchange(false, std::memory_order_acq_rel) && audio) {
        if (audio->native) {
            audio->native->panic();
            nativeRestart.store(true, std::memory_order_release);
            wake.signal();
        }
    }
    const auto input = panel.fetch_and(63, std::memory_order_acq_rel);
    if (audio && audio->native)
        audio->native->panelInput(std::uint8_t(input & 63), std::uint8_t((input >> 8) & 63));
}
LoaderSession::ProjectSave LoaderSession::projectSave(const std::atomic<float>& gain,
                                                      HostState* original) const {
    ProjectSave saved;
    std::uint64_t memoryGeneration;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (original) {
            *original = originalHostState;
            if (*original)
                return {};
        }
        if (failedProject && failedProject->gain)
            return {failedProject->directory, failedProject->firmware, *failedProject->gain,
                    failedProject->memory, *failedProject->cards};
        if (restoring && restoring->gain)
            return {restoring->directory, restoring->firmware, *restoring->gain, restoring->memory,
                    *restoring->cards};
        const auto trim =
            committedGain && committedGain->generation > appliedGainGeneration.load(std::memory_order_acquire)
                ? committedGain->value
                : gain.load(std::memory_order_relaxed);
        saved = {state.loaded ? state.activeDirectory : state.referenceDirectory, state.firmwareVersion, trim,
                 state.bootMemory, state.cards};
        memoryGeneration = state.memoryGeneration;
    }
    MemoryState live;
    if (nativeMemoryState(live) && live.generation == memoryGeneration)
        saved.memory = std::make_shared<const u110::BatteryImage>(std::move(live.memory));
    return saved;
}
void LoaderSession::panelButton(unsigned button, bool down) noexcept {
    if (button >= 6)
        return;
    const unsigned bit = 1u << button;
    unsigned previous = panel.load(std::memory_order_relaxed), next;
    do {
        next = down ? (previous | bit) : ((previous & ~bit) | (bit << 8));
    } while (
        !panel.compare_exchange_weak(previous, next, std::memory_order_release, std::memory_order_relaxed));
    if (idleWake)
        idleWake->signal();
}
void LoaderSession::cancelPanelButton(unsigned button) noexcept {
    if (button >= 6)
        return;
    // Drop only the held bit. A normal release would enqueue a pulse for
    // the next audio block. Preserve completed taps already waiting there.
    panel.fetch_and(~(1u << button), std::memory_order_release);
    if (idleWake)
        idleWake->signal();
}
void LoaderSession::publishNativeState() noexcept {
    if (!audio || !audio->native)
        return;
    const auto revision = audio->native->batteryRevision();
    if (audio->generation != publishedMemoryGeneration || revision != publishedMemoryRevision) {
        if (liveMemory.publishWith([&](MemoryState& slot) noexcept {
                const auto& memory = audio->native->audioState().memory;
                slot.memory.backup = memory.backup;
                slot.memory.external = memory.external;
                slot.generation = audio->generation;
            })) {
            publishedMemoryGeneration = audio->generation;
            publishedMemoryRevision = revision;
        }
    }
    const auto panelRevision = audio->native->panelRevision();
    if (audio->generation != publishedPanelGeneration || panelRevision != publishedPanelRevision) {
        if (livePanel.publish({audio->native->panelFrame(), audio->generation})) {
            publishedPanelGeneration = audio->generation;
            publishedPanelRevision = panelRevision;
        }
    }
}
bool LoaderSession::nativeState(NativeState& state) const noexcept {
    PanelState panelState;
    MemoryState memory;
    if (!nativePanel(panelState) || !nativeMemoryState(memory) || panelState.generation != memory.generation)
        return false;
    state = {panelState.panel, std::move(memory.memory), memory.generation};
    return true;
}
void LoaderSession::requestIdleReset() noexcept {
    const auto generation = audioGeneration();
    if (!generation || ready.load(std::memory_order_acquire))
        return;
    publishNativeState();
    idleResetGeneration.store(generation, std::memory_order_relaxed);
    idleReset.store(++idleResetSequence, std::memory_order_release);
    wake.signal();
}
void LoaderSession::resetAudio() {
    cancelIdleReset();
    if (audio && audio->native && !ready.load(std::memory_order_acquire))
        audio->native->resetStopped();
    publishedMemoryGeneration = 0;
    publishedPanelGeneration = 0;
    panic.store(false);
}
void LoaderSession::renderAudio(float* left, float* right, std::size_t n, double rate, float gain,
                                float* const* dryOutputs, bool* dryValid) {
    if (!audio || !audio->native || muteUntilGeneration.load(std::memory_order_acquire)) {
        u110::silenceOutputs(left, right, n, dryOutputs, dryValid);
        return;
    }
    audio->native->render(left, right, n, rate, gain, dryOutputs, dryValid);
    const int code = audio->native->fault();
    if (code != fault.load(std::memory_order_relaxed)) {
        if (code) {
            const auto& state = audio->native->audioState();
            faultDetails.publishWith([&](FaultDetails& out) noexcept {
                const auto copy = [](auto& dest, const std::string& text) {
                    const auto size = std::min(text.size(), dest.size() - 1);
                    std::copy_n(text.data(), size, dest.data());
                    dest[size] = 0;
                };
                out.code = code;
                out.pc = state.pc;
                out.address = state.address;
                out.overruns = state.midiOverruns;
                out.disabledDrops = state.midiDisabledDrops;
                if (state.reason == "cycle_budget")
                    out.reason[0] = 0;
                else
                    copy(out.reason, state.reason);
                copy(out.operation, state.operation);
                copy(out.device, state.device);
            });
        }
        fault.store(code, std::memory_order_release);
    }
    // After sustained healthy playback a later fault starts a new incident.
    if (!code && triedWarm.load(std::memory_order_relaxed) && rate > 0) {
        healthyAfterWarm += double(n) / rate;
        if (healthyAfterWarm >= 2.)
            triedWarm.store(false, std::memory_order_relaxed);
    }
}
bool LoaderSession::auditionAudio(bool on) {
    return audioGeneration() && audio->native->audition(on);
}
void LoaderSession::midiAudio(const std::uint8_t* bytes, std::size_t n) {
    if (audioGeneration() && audio->native->midi(bytes, n) == u110::MidiAction::requestRestart) {
        nativeRestart.store(true, std::memory_order_release);
        wake.signal();
    }
}
bool LoaderSession::sysexAudio(const std::uint8_t* bytes, std::size_t n) noexcept {
    return audioGeneration() && audio->native->sysex(bytes, n);
}
// Audio owner only. Include bytes queued ahead of the last packet and
// the same firmware settling interval used between file packets.
std::uint64_t LoaderSession::replayDeadline() const noexcept {
    constexpr auto settle = std::uint64_t(u110::firmwareClockHz) * u110::safeSysExGapMicroseconds / 1000000;
    return audio->native->midiCableEnd() + settle;
}
bool LoaderSession::replayPublished(std::uint64_t deadline) const noexcept {
    return audioGeneration() && audio->native->cycles() >= deadline &&
           publishedMemoryGeneration == audio->generation &&
           publishedMemoryRevision == audio->native->batteryRevision();
}
bool LoaderSession::firmwareWorkPending() const noexcept {
    return audioGeneration() && audio->native->firmwareWorkPending();
}
bool LoaderSession::takeMidiOut(std::uint8_t& byte) noexcept {
    return audio && audio->native && audio->native->takeMidiOut(byte);
}
std::uint64_t LoaderSession::audioGeneration() const noexcept {
    return audio && audio->native && !muteUntilGeneration.load(std::memory_order_acquire) ? audio->generation
                                                                                          : 0;
}
bool LoaderSession::requestBoot(bool cold) {
    {
        std::lock_guard<std::mutex> lock(mutex);
        touchStatus();
        if (!state.loaded || state.busy)
            return false;
        state.busy = true;
        state.failure = LoaderFailure::None;
        if (!cold && audioFault())
            triedWarm.store(true);
        pending = Job{++state.generation, BootJob{cold}};
        state.message =
            cold ? "Cold boot: initializing factory sound RAM..." : "Warm boot: retaining sound RAM...";
        state.exportData.reset();
        state.exportGeneration = 0;
        panel.store(0);
        panic.store(false);
        nativeRestart.store(false);
        muteUntilGeneration.store(state.generation, std::memory_order_release);
    }
    wake.signal();
    return true;
}
LoaderSession::LoaderSession(WorkerWake* idle, PrepareRomFolderSave saveFolder, WorkerHooks hooks)
    : idleWake(idle), prepareRomFolderSave(std::move(saveFolder)), workerHooks(std::move(hooks)),
      worker([this] { run(); }) {
}
LoaderSession::~LoaderSession() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
        pending.reset();
    }
    wake.signal();
    worker.join();
    delete ready.exchange(nullptr);
    delete readyCards.exchange(nullptr);
    delete readyIdleReset.exchange(nullptr);
    delete audio;
    reclaim();
}
bool LoaderSession::request(const std::string& directory, std::shared_ptr<const u110::BatteryImage> memory,
                            const std::string& firmwareVersion, RomLoad source,
                            std::optional<RestoreOrigin> restoreOrigin, u110::PcmCardSlots cards,
                            std::optional<float> restoreGain, HostState hostState) {
    if (!firmwareVersion.empty() && !u110::supportedFirmware(firmwareVersion)) {
        reportError("Unsupported U-110 firmware version.");
        return false;
    }
    if (directory.size() > u110::maxRomPathBytes ||
        (!directory.empty() && !std::filesystem::path(directory).is_absolute())) {
        reportError("Choose an absolute ROM-folder path of at most 4096 bytes.");
        return false;
    }
    const auto keepsCards =
        source == RomLoad::Restore || source == RomLoad::Default || source == RomLoad::UserDefault;
    auto job = std::make_shared<const LoadJob>(LoadJob{
        directory, firmwareVersion, std::move(memory), source, std::move(restoreOrigin),
        keepsCards ? std::optional<u110::PcmCardSlots>(std::move(cards)) : std::nullopt, restoreGain});
    {
        std::lock_guard<std::mutex> lock(mutex);
        touchStatus();
        if (source == RomLoad::UserDefault &&
            (unresolvedLocked() || state.busy || !state.loaded || state.firmwareVersion != firmwareVersion))
            return false;
        if (source == RomLoad::Config && failedProject) {
            if (!firmwareVersion.empty() && !failedProject->firmware.empty() &&
                firmwareVersion != failedProject->firmware) {
                state.failure = LoaderFailure::Restore;
                state.message = "Saved sound requires firmware " + failedProject->firmware + ".";
                return false;
            }
            source = RomLoad::Relink;
            auto retry = *failedProject;
            retry.directory = directory;
            retry.source = source;
            job = std::make_shared<const LoadJob>(std::move(retry));
        }
        startupPending = source == RomLoad::Default;
        if (source == RomLoad::Restore) {
            originalHostState = std::move(hostState);
            rejectedProject = false;
            failedProject.reset();
            if (state.previousState && state.previousState->kind == RestoreOrigin::Kind::UserDefault)
                muteUntilGeneration.store(state.generation + 1, std::memory_order_release);
        }
        state.referenceDirectory = directory;
        state.busy = true;
        state.failure = LoaderFailure::None;
        ++state.generation;
        if (muteUntilGeneration.load())
            muteUntilGeneration.store(state.generation, std::memory_order_release);
        panel.store(0, std::memory_order_relaxed);
        state.exportData.reset();
        state.exportGeneration = 0;
        restoring = (source == RomLoad::Restore || source == RomLoad::Relink) ? job : nullptr;
        state.restoringState = restoring && restoring->origin.has_value();
        pending = Job{state.generation, std::move(job)};
        state.message = state.restoringState ? "Restoring saved session..."
                        : directory.empty()  ? "Unloading ROMs..."
                                             : "Reading and verifying ROM files...";
    }
    wake.signal();
    return true;
}
std::uint64_t LoaderSession::requestCard(unsigned slot, const std::string& path, const std::string& expectedHash) {
    if (slot >= u110::PcmCardSlots{}.size())
        return 0;
    std::uint64_t ticket;
    {
        std::lock_guard<std::mutex> lock(mutex);
        touchStatus();
        if (!expectedHash.empty() && (path.empty() || state.cards[slot].mounted ||
                                      state.cards[slot].sha256 != expectedHash))
            return 0;
        if (!state.loaded || state.busy || (path.empty() && state.cards[slot].path.empty()))
            return 0;
        state.busy = true;
        state.failure = LoaderFailure::None;
        ticket = ++state.generation;
        pending = Job{ticket, CardJob{slot, !expectedHash.empty(), path}};
        state.exportData.reset();
        state.exportGeneration = 0;
        state.message = path.empty() ? "Removing PCM card..." : "Checking card...";
    }
    wake.signal();
    return ticket;
}

u110::PcmCardSlots LoaderSession::cardSlots() const {
    std::lock_guard<std::mutex> lock(mutex);
    return state.cards;
}

bool LoaderSession::requestSysexFile(const std::string& path, SysexFileAction action) {
    auto extension = std::filesystem::path(path).extension().string();
    for (auto& c : extension)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    if ((action != SysexFileAction::Import && action != SysexFileAction::ExportPatch &&
         action != SysexFileAction::ExportBank) ||
        path.size() > 4096 || !std::filesystem::path(path).is_absolute() || extension != ".syx") {
        reportError("Choose an absolute .syx file path of at most 4096 bytes", LoaderFailure::SysEx);
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        touchStatus();
        if (state.busy || !state.loaded) {
            state.failure = LoaderFailure::SysEx;
            state.message = "Wait for U-110 ready before using SysEx files";
            return false;
        }
        state.exportData.reset();
        state.exportGeneration = 0;
        panel.store(0);
        state.busy = true;
        state.failure = LoaderFailure::None;
        pending = Job{++state.generation, SysexJob{action, path, {}}};
        state.message = action == SysexFileAction::Import ? "Checking and importing SysEx on the worker..."
                                                          : "Exporting a firmware SysEx dump...";
    }
    wake.signal();
    return true;
}
std::uint64_t LoaderSession::queueTransfer(SysexFileAction action, std::shared_ptr<const u110::Bytes> bytes) {
    std::uint64_t ticket = 0;
    {
        std::lock_guard<std::mutex> lock(mutex);
        touchStatus();
        if (state.busy || !state.loaded) {
            state.failure = LoaderFailure::SysEx;
            state.message = "Wait for U-110 ready before MIDI transfers";
            return 0;
        }
        state.exportData.reset();
        state.exportGeneration = 0;
        state.busy = true;
        state.failure = LoaderFailure::None;
        ticket = cancellableTransfer = ++state.generation;
        pending = Job{ticket, SysexJob{action, {}, std::move(bytes)}};
        state.message = "Preparing MIDI SysEx transfer...";
    }
    wake.signal();
    return ticket;
}
std::uint64_t LoaderSession::requestSysexDump(bool bank) {
    return queueTransfer(bank ? SysexFileAction::PrepareBank : SysexFileAction::PreparePatch, {});
}
std::uint64_t LoaderSession::requestSysexBytes(const u110::Bytes& bytes) {
    if (bytes.empty() || bytes.size() > 65536) {
        reportError("Invalid received SysEx size", LoaderFailure::SysEx);
        return 0;
    }
    return queueTransfer(SysexFileAction::ImportBytes, std::make_shared<const u110::Bytes>(bytes));
}
void LoaderSession::cancelSysexTransfer(std::uint64_t ticket) {
    std::lock_guard<std::mutex> lock(mutex);
    touchStatus();
    if (state.generation != ticket || !state.busy || cancellableTransfer != ticket)
        return;
    ++state.generation;
    state.busy = false;
    state.failure = LoaderFailure::None;
    pending.reset();
    state.message = "MIDI transfer cancelled; active patch retained.";
}
bool LoaderSession::unresolvedProject() const {
    std::lock_guard<std::mutex> lock(mutex);
    return unresolvedLocked();
}
// Caller holds mutex and has checked the worker generation. Panic, warm
// boot, imports and unrelated failures cannot resolve a missing project.
void LoaderSession::finishRestore(bool success) {
    if (!restoring)
        return;
    if (success) {
        originalHostState.reset();
        rejectedProject = false;
        failedProject.reset();
    } else if (restoring->source == RomLoad::Restore) {
        failedProject = restoring;
    }
    restoring.reset();
}
bool LoaderSession::discardUnresolved(std::uint64_t expectedRevision) {
    const std::lock_guard lock(mutex);
    if (state.busy || !unresolvedLocked() || editorRevision() != expectedRevision)
        return false;
    touchStatus();
    failedProject.reset();
    originalHostState.reset();
    rejectedProject = false;
    muteUntilGeneration.store(0, std::memory_order_release);
    state.failure = LoaderFailure::None;
    state.message = state.loaded ? "U-110 ready." : "Choose a ROM folder in Config.";
    ++state.completed;
    return true;
}
void LoaderSession::rejectProject(const std::string& reason, HostState bytes) {
    std::lock_guard<std::mutex> lock(mutex);
    touchStatus();
    originalHostState = std::move(bytes);
    rejectedProject = true;
    failedProject.reset();
    if (startupPending || restoring) {
        ++state.generation;
        pending.reset();
        restoring.reset();
        startupPending = state.busy = state.restoringState = false;
    }
    if (state.previousState && state.previousState->kind == RestoreOrigin::Kind::UserDefault)
        muteUntilGeneration.store(state.generation + 1, std::memory_order_release);
    state.failure = LoaderFailure::Restore;
    state.message = "State restore failed: " + reason;
}
void LoaderSession::reportError(const std::string& error, LoaderFailure failure) {
    std::lock_guard<std::mutex> lock(mutex);
    touchStatus();
    state.message = error;
    state.failure = failure;
    state.cardChange = {};
}
LoaderView LoaderSession::view() const {
    std::lock_guard<std::mutex> lock(mutex);
    return state;
}
LoaderSession::EditorStatus LoaderSession::editorStatus(bool includeMessage) const {
    std::lock_guard<std::mutex> lock(mutex);
    const auto cardChange =
        state.cardChange.ticket == state.generation ? state.cardChange : CardChangeResult{};
    return {state.busy,
            state.loaded,
            state.memoryGeneration,
            state.completed,
            state.boot,
            (includeMessage || state.busy || !state.loaded || state.failure != LoaderFailure::None)
                ? state.message
                : std::string{},
            state.previousState,
            state.restoringState,
            cardChange,
            state.failure,
            unresolvedLocked()};
}
LoaderSession::FirmwareSelection LoaderSession::firmwareSelection() const {
    std::lock_guard<std::mutex> lock(mutex);
    return {state.referenceDirectory, state.firmwareVersion, state.firmwareVersions};
}
void LoaderSession::prepareIdleReset(std::uint64_t ticket,
                                     const std::shared_ptr<const u110::NativeRoms>& roms) {
    const auto generation = idleResetGeneration.load(std::memory_order_relaxed);
    std::shared_ptr<const u110::BatteryImage> fallback;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (state.memoryGeneration == generation && state.loaded && !pending)
            fallback = state.bootMemory;
    }
    if (fallback && roms && idleReset.load(std::memory_order_acquire) == ticket) {
        try {
            MemoryState live;
            const auto* memory =
                nativeMemoryState(live) && live.generation == generation ? &live.memory : fallback.get();
            auto next = std::make_unique<AudioSlot>();
            next->generation = generation;
            next->idleResetTicket = ticket;
            next->native = std::make_unique<u110::NativeEngine>(roms, memory);
            if (idleReset.load(std::memory_order_acquire) == ticket) {
                if (workerHooks.beforeIdleResetPublish)
                    workerHooks.beforeIdleResetPublish();
                delete readyIdleReset.exchange(next.release(), std::memory_order_acq_rel);
                if (idleWake)
                    idleWake->signal();
                return;
            }
        } catch (const std::exception& error) {
            std::lock_guard<std::mutex> lock(mutex);
            if (state.memoryGeneration == generation && !state.busy && idleReset.load() == ticket) {
                touchStatus();
                state.failure = LoaderFailure::Boot;
                state.message = "Idle reset failed: " + std::string(error.what());
            }
        }
    }
    idleReset.compare_exchange_strong(ticket, 0, std::memory_order_acq_rel);
    if (idleWake)
        idleWake->signal();
}
// Called under the loader mutex, after checking the request generation.
void LoaderSession::reportOperationFailure(SysexFileAction action, RomLoad source, const std::string& error) {
    const char* prefix = "SysEx file operation failed: ";
    state.failure = LoaderFailure::SysEx;
    if (source == RomLoad::Restore || source == RomLoad::Relink) {
        prefix = "State restore failed: ";
        state.failure = LoaderFailure::Restore;
    } else if (source == RomLoad::UserDefault) {
        prefix = "User default restore failed: ";
        state.failure = LoaderFailure::RomLoad;
    } else if (action == SysexFileAction::ColdBoot || action == SysexFileAction::WarmBoot) {
        prefix = "Boot failed: ";
        state.failure = LoaderFailure::Boot;
    } else if (action == SysexFileAction::Load || action == SysexFileAction::Restart) {
        prefix = "ROM load failed: ";
        state.failure = LoaderFailure::RomLoad;
    } else if (action == SysexFileAction::CardChange) {
        prefix = "PCM card change failed: ";
        state.failure = LoaderFailure::Card;
    }
    state.message = prefix + error;
    if (state.loaded) {
        state.referenceDirectory = state.activeDirectory;
    }
}

void LoaderSession::publishEngine(std::unique_ptr<AudioSlot> candidate,
                                  std::shared_ptr<u110::ProbeResult> boot,
                                  std::shared_ptr<const u110::BatteryImage> memory,
                                  std::uint64_t restoreGeneration) {
    state.loaded = bool(candidate->native);
    state.boot = std::move(boot);
    state.bootMemory = std::move(memory);
    state.memoryGeneration = state.loaded ? candidate->generation : restoreGeneration;
    candidate->restoredGain = committedGain;
    delete ready.exchange(candidate.release(), std::memory_order_acq_rel);
    if (idleWake)
        idleWake->signal();
}

namespace {
// Worker's private plan. Only an automatic startup may fall back to blank
// memory. A manual restore always uses the previously verified snapshot.
struct RestorePlan {
    std::optional<RestoreOrigin> origin;
    std::optional<float> gain;
    std::shared_ptr<const u110::BatteryImage> memory;
    std::uint64_t generation = 0;
    u110::PcmCardSlots cards;

    void select(LoaderSession::RomLoad source, const std::string& selected, const std::string& active,
                const LoaderSession::WorkerHooks& hooks) {
        using Load = LoaderSession::RomLoad;
        if (source == Load::UserDefault && (!memory || !gain))
            throw std::runtime_error("Missing verified user default.");
        if (source == Load::Config && selected != active)
            *this = {};
        const bool startup = source == Load::Default || (source == Load::Config && !memory);
        if (!startup || !hooks.readDefault)
            return;
        auto sound = hooks.readDefault(selected);
        if (sound.memory) {
            memory = std::move(sound.memory);
            cards = std::move(sound.cards);
            gain = sound.gain;
            origin = RestoreOrigin{0, {}, RestoreOrigin::Kind::UserDefault};
        } else if (!sound.problem.empty())
            fallback(sound.problem);
    }
    void fallback(const std::string& reason) {
        *this = {};
        origin = RestoreOrigin{0, reason, RestoreOrigin::Kind::InvalidDefault};
    }
};

// Own the candidate until the worker checks the request generation. Card-only
// updates share the base image and deliberately do not boot a replacement CPU.
struct PreparedMedia {
    std::shared_ptr<const u110::NativeRoms> roms, base;
    PcmCardImages cards;
    std::unique_ptr<u110::NativeEngine> engine;
    std::shared_ptr<u110::ProbeResult> boot;
    void prepareBoot(const u110::BatteryImage* memory) {
        engine = std::make_unique<u110::NativeEngine>(roms, memory);
        boot = std::make_shared<u110::ProbeResult>(engine->snapshot());
    }
    void prepareCardChange(RestorePlan& plan, const u110::PcmCardSlots& active, const PcmCardImages& images,
                           std::optional<unsigned> slot,
                           const std::shared_ptr<const u110::NativeRoms>& original) {
        cards = prepareCards(plan.cards, active, images, slot);
        roms = u110::withPcmCards(original, cards, plan.cards);
    }
    void load(const std::string& directory, const std::string& requestedVersion,
              std::vector<std::string>& versions, std::string& selectedVersion, LoaderSession::RomLoad source,
              const std::string& activeVersion, const LoaderSession::WorkerHooks& workerHooks,
              RestorePlan& plan, const u110::PcmCardSlots& activeCards, const PcmCardImages& cardImages) {
        base = workerHooks.loadRoms
                   ? workerHooks.loadRoms(directory, requestedVersion, versions, selectedVersion)
                   : loadNativeRoms(directory, requestedVersion, versions, selectedVersion);
        plan.select(source, selectedVersion, activeVersion, workerHooks);
        try {
            // Check external images again even if the same paths are mounted.
            cards = prepareCards(plan.cards, activeCards, plan.gain ? PcmCardImages{} : cardImages, {});
            roms = u110::withPcmCards(base, cards, plan.cards);
            prepareBoot(plan.memory.get());
        } catch (const std::exception& problem) {
            if (source == LoaderSession::RomLoad::UserDefault || !plan.gain)
                throw;
            plan.fallback(problem.what());
            cards = {};
            roms = base;
            prepareBoot(nullptr);
        }
    }
};

bool commitFolderSafely(const std::function<bool()>& commit) noexcept {
    try {
        return commit && commit();
    } catch (...) {
        return false;
    }
}
} // namespace

// Called with the state mutex held after the candidate has been published.
void LoaderSession::completeRestore(SysexFileAction action, const std::string& directory,
                                    std::vector<std::string> versions, std::string selectedVersion,
                                    const std::string& operationMessage, std::optional<RestoreOrigin> origin,
                                    bool saveConfiguration,
                                    const std::function<bool()>& commitConfiguration) {
    state.activeDirectory = directory;
    state.firmwareVersions = state.loaded ? std::move(versions) : std::vector<std::string>{};
    state.firmwareVersion = state.loaded ? std::move(selectedVersion) : std::string{};
    state.message =
        (action == SysexFileAction::Import || action == SysexFileAction::ImportBytes) ? operationMessage
        : state.loaded ? "U-110 ready. Panel controls, patch bank and firmware MIDI routing are active."
                       : "Choose the folder containing your U-110 firmware and four internal wave ROMs.";
    if (action == SysexFileAction::Load || action == SysexFileAction::ColdBoot ||
        action == SysexFileAction::WarmBoot || action == SysexFileAction::Restart)
        state.previousState = state.loaded ? std::move(origin) : std::nullopt;
    finishRestore(true);
    if (saveConfiguration && !commitFolderSafely(commitConfiguration)) {
        state.failure = LoaderFailure::SaveConfiguration;
        state.message = "Could not save the default ROM folder.";
    }
}

void LoaderSession::run() {
    std::shared_ptr<const u110::NativeRoms> nativeRoms, baseRoms;
    PcmCardImages cardImages;
    std::uint64_t lastIdleReset = 0;
    for (;;) {
        std::uint64_t generation = 0;
        try {
            std::string directory, filePath, requestedVersion, selectedVersion;
            std::vector<std::string> versions;
            SysexFileAction action = SysexFileAction::Load;
            RomLoad source = RomLoad::Instance;
            RestorePlan plan;
            std::string activeVersion;
            std::shared_ptr<const u110::Bytes> transferBytes;
            u110::PcmCardSlots activeCards;
            std::optional<unsigned> changedCard;
            {
                std::unique_lock<std::mutex> lock(mutex);
                if (stopping)
                    return;
                if (!pending && !nativeRestart.load(std::memory_order_acquire)) {
                    const auto reset = idleReset.load(std::memory_order_acquire);
                    const bool prepareReset = reset && reset != lastIdleReset;
                    lock.unlock();
                    if (prepareReset) {
                        lastIdleReset = reset;
                        prepareIdleReset(reset, nativeRoms);
                    } else if (retired.load(std::memory_order_acquire))
                        reclaim();
                    else
                        wake.wait();
                    continue;
                }
                if (pending) {
                    auto job = std::move(*pending);
                    pending.reset();
                    generation = job.generation;
                    if (auto* payload = std::get_if<std::shared_ptr<const LoadJob>>(&job.work)) {
                        const auto& load = **payload;
                        source = load.source;
                        directory = load.directory;
                        activeVersion = state.firmwareVersion;
                        requestedVersion = load.firmware;
                        plan.origin = load.origin;
                        plan.memory = load.memory;
                        if (source == RomLoad::UserDefault)
                            plan.gain = load.gain;
                        activeCards = state.cards;
                        plan.cards = load.cards.value_or(activeCards);
                    } else if (auto* boot = std::get_if<BootJob>(&job.work)) {
                        action = boot->cold ? SysexFileAction::ColdBoot : SysexFileAction::WarmBoot;
                    } else if (auto* card = std::get_if<CardJob>(&job.work)) {
                        action = SysexFileAction::CardChange;
                        changedCard = card->slot;
                        activeCards = state.cards;
                        plan.cards = activeCards;
                        // Relinking retains the saved number and fingerprint for readPcmCard.
                        if (!card->relink)
                            plan.cards[card->slot] = {};
                        plan.cards[card->slot].path = std::move(card->path);
                    } else {
                        auto& sysex = std::get<SysexJob>(job.work);
                        action = sysex.action;
                        filePath = std::move(sysex.path);
                        transferBytes = std::move(sysex.bytes);
                    }
                } else {
                    nativeRestart.exchange(false, std::memory_order_acq_rel);
                    if (!state.loaded)
                        continue;
                    touchStatus();
                    action = SysexFileAction::Restart;
                    state.busy = true;
                    state.failure = LoaderFailure::None;
                    generation = ++state.generation;
                    state.message = "Resetting native engine...";
                }
                if (action != SysexFileAction::Load && action != SysexFileAction::CardChange) {
                    directory = state.activeDirectory;
                    selectedVersion = state.firmwareVersion;
                    versions = state.firmwareVersions;
                }
                const bool keepMemory = action != SysexFileAction::ColdBoot &&
                                        action != SysexFileAction::CardChange && source != RomLoad::Default &&
                                        source != RomLoad::Restore && source != RomLoad::Relink &&
                                        source != RomLoad::UserDefault;
                if (!plan.memory && keepMemory) {
                    plan.generation = state.memoryGeneration;
                    MemoryState saved;
                    if (nativeMemoryState(saved) && saved.generation == plan.generation)
                        plan.memory = std::make_shared<const u110::BatteryImage>(saved.memory);
                    else
                        plan.memory = state.bootMemory;
                }
            }
            auto candidate = std::make_unique<AudioSlot>();
            candidate->generation = generation;
            PreparedMedia media;
            std::string error, operationMessage;
            u110::Bytes exportBytes;
            CardChangeResult cardChange;
            const auto requireTransferMemory = [&] {
                if (!nativeRoms || !plan.memory)
                    throw std::runtime_error("Load the U-110 ROMs before using SysEx files");
            };
            const auto prepareImport = [&] {
                requireTransferMemory();
                const auto bytes = action == SysexFileAction::Import ? readSysex(filePath) : *transferBytes;
                const auto contents = u110::parsePatchFile(bytes);
                const auto memory = u110::importPatchFile(*nativeRoms, *plan.memory, bytes);
                media.roms = nativeRoms;
                media.prepareBoot(&memory);
                operationMessage = contents.temporary
                                       ? "Imported temporary patch. Ready to play."
                                       : "Imported " + std::to_string(contents.patches) +
                                             " stored patches. Select a patch to recall the changes.";
            };
            try {
                switch (action) {
                case SysexFileAction::Load:
                    if (directory.empty())
                        break;
                    media.load(directory, requestedVersion, versions, selectedVersion, source, activeVersion,
                               workerHooks, plan, activeCards, cardImages);
                    break;
                case SysexFileAction::ColdBoot:
                case SysexFileAction::WarmBoot:
                case SysexFileAction::Restart:
                    media.roms = nativeRoms;
                    media.prepareBoot(plan.memory.get());
                    break;
                case SysexFileAction::CardChange:
                    media.prepareCardChange(plan, activeCards, cardImages, changedCard, baseRoms);
                    break;
                case SysexFileAction::Import:
                case SysexFileAction::ImportBytes: {
                    prepareImport();
                    break;
                }
                case SysexFileAction::ExportPatch:
                case SysexFileAction::ExportBank:
                case SysexFileAction::PreparePatch:
                case SysexFileAction::PrepareBank:
                    requireTransferMemory();
                    exportBytes = u110::exportPatchFile(*nativeRoms, *plan.memory,
                                                        action == SysexFileAction::ExportBank ||
                                                            action == SysexFileAction::PrepareBank);
                    operationMessage =
                        "Exported " +
                        std::string(action == SysexFileAction::ExportBank ? "64 stored patches"
                                                                          : "the current temporary patch") +
                        " to .syx.";
                    break;
                }
            } catch (const CardChangeError& e) {
                cardChange = {e.status, generation, e.what(), e.occupiedSlot};
                error = e.what();
            } catch (const std::exception& e) {
                error = e.what();
                if (action == SysexFileAction::CardChange)
                    cardChange = {CardChangeResult::Status::Failed, generation, error, {}};
            }
            candidate->native = std::move(media.engine);
            const bool exportFile =
                action == SysexFileAction::ExportPatch || action == SysexFileAction::ExportBank;
            std::optional<StagedSysex> stagedExport;
            if (exportFile && error.empty()) {
                try {
                    stagedExport.emplace(filePath);
                    stagedExport->write(exportBytes);
                } catch (const std::exception& e) {
                    error = e.what();
                }
            }
            const bool saveConfiguration =
                error.empty() && candidate->native && (prepareRomFolderSave || workerHooks.stageSettings) &&
                (source == RomLoad::Config || source == RomLoad::Relink || source == RomLoad::Restore);
            std::function<bool()> commitConfiguration;
            if (saveConfiguration) {
                try {
                    commitConfiguration = workerHooks.stageSettings
                                              ? workerHooks.stageSettings(directory, selectedVersion,
                                                                          source != RomLoad::Restore)
                                              : prepareRomFolderSave(directory, source != RomLoad::Restore);
                } catch (...) {
                } // A settings write failure must not discard a working engine.
            }
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (stopping)
                    return;
                if (generation != state.generation)
                    continue;
                touchStatus();
                if (stagedExport && error.empty()) {
                    const auto commitError = stagedExport->commit();
                    if (commitError == std::errc::file_exists)
                        error = "The export destination already exists. Choose a new .syx filename.";
                    else if (commitError)
                        error = "Cannot commit SysEx export: " + commitError.message();
                }
                startupPending = false;
                const auto finishedRestore = restoring;
                state.failure = LoaderFailure::None;
                state.busy = false;
                state.restoringState = false;
                ++state.completed;
                if (!error.empty()) {
                    if (cardChange.failed())
                        state.cardChange = std::move(cardChange);
                    finishRestore(false);
                    if (!failedProject || !state.previousState ||
                        state.previousState->kind != RestoreOrigin::Kind::UserDefault)
                        muteUntilGeneration.store(0, std::memory_order_release);
                    reportOperationFailure(action, source, error);
                } else if (action == SysexFileAction::PreparePatch ||
                           action == SysexFileAction::PrepareBank) {
                    state.exportData = std::make_shared<const u110::Bytes>(std::move(exportBytes));
                    state.exportGeneration = generation;
                    state.message = "Firmware SysEx dump ready for MIDI transfer.";
                } else if (action == SysexFileAction::ExportPatch || action == SysexFileAction::ExportBank) {
                    state.message = operationMessage;
                } else if (changedCard) {
                    state.cards = std::move(plan.cards);
                    cardImages = std::move(media.cards);
                    nativeRoms = std::move(media.roms);
                    candidate->cardRoms = nativeRoms;
                    candidate->generation = state.memoryGeneration;
                    delete readyCards.exchange(candidate.release(), std::memory_order_acq_rel);
                    if (idleWake)
                        idleWake->signal();
                    const bool inserted = state.cards[*changedCard].mounted;
                    state.cardChange = {inserted ? CardChangeResult::Status::Inserted
                                                 : CardChangeResult::Status::Removed,
                                        generation,
                                        {},
                                        {}};
                    state.message = inserted ? "PCM card inserted." : "PCM card removed.";
                } else {
                    auto memory =
                        candidate->native
                            ? std::make_shared<const u110::BatteryImage>(candidate->native->batteryImage())
                            : plan.memory;
                    if (plan.gain)
                        committedGain = RestoreGain{generation, *plan.gain};
                    if (finishedRestore && finishedRestore->gain)
                        committedGain = RestoreGain{generation, *finishedRestore->gain};
                    nativeRoms = std::move(media.roms);
                    if (action != SysexFileAction::WarmBoot)
                        triedWarm.store(false);
                    publishEngine(std::move(candidate), std::move(media.boot), std::move(memory),
                                  plan.generation);
                    if (action == SysexFileAction::Load) {
                        if (directory.empty())
                            for (auto& slot : plan.cards)
                                slot.mounted = false;
                        state.cards = std::move(plan.cards);
                        cardImages = std::move(media.cards);
                        baseRoms = std::move(media.base);
                    }
                    completeRestore(action, directory, std::move(versions), std::move(selectedVersion),
                                    operationMessage, std::move(plan.origin), saveConfiguration,
                                    commitConfiguration);
                }
            }
        } catch (...) {
            // A failing hook or unexpected worker exception must not terminate
            // the host or overwrite the status of a newer request.
            std::lock_guard<std::mutex> lock(mutex);
            if (stopping)
                return;
            if (!generation) {
                auto ticket = lastIdleReset;
                idleReset.compare_exchange_strong(ticket, 0);
                if (idleWake)
                    idleWake->signal();
            }
            if (pending || (generation && generation != state.generation))
                continue;
            touchStatus();
            finishRestore(false);
            startupPending = false;
            state.busy = state.restoringState = false;
            muteUntilGeneration.store(0, std::memory_order_release);
            ++state.completed;
            state.failure = LoaderFailure::Validation;
            try {
                state.message = "Unexpected loader error. Retry the operation.";
            } catch (...) {
                state.message.clear();
            }
        }
    }
}
