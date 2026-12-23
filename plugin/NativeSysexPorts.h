#pragma once
#include "MidiBackend.h"
#include "playback_limits.h"
#include "WorkerWake.h"
#include "MidiActivity.h"
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <functional>

// Selected ports persist for this processor instance; the original live CPU
// receives the bytes and generates every response/dump. No clone/file actions.
class NativeSysexPorts {
  public:
    struct Packet {
        std::array<std::uint8_t, u110::maxSysExPacketBytes> bytes{};
        unsigned size = 0;
        std::uint64_t generation = 0, epoch = 0, replayEnd = 0;
        bool fromFile = false;
    };
    struct View {
        juce::String input, output;
        std::string message = "Select direct SysEx ports, then use the native U-110 menus.";
        bool inputOpen = false, outputOpen = false, inputError = false, outputError = false;
        std::uint64_t received = 0, sent = 0;
    };
    using ReplayReader = std::function<std::vector<std::uint8_t>(const juce::File&)>;
    explicit NativeSysexPorts(MidiActivity&, std::shared_ptr<MidiTransferBackend> backend = {},
                              WorkerWake* idle = nullptr, ReplayReader reader = {});
    ~NativeSysexPorts();
    void configure(const juce::String& input, const juce::String& output);
    void resetInput();
    void setSafePacing(bool) noexcept;
    bool safePacing() const noexcept;
    View view() const;
    static constexpr std::size_t fileLimit = 1024 * 1024;
    bool replayFile(std::vector<std::uint8_t>);
    bool queueReplayFile(const juce::File&);
    void clearCapture();
    std::vector<std::uint8_t> capturedSysex() const;
    std::size_t capturedSize() const;
    bool captureFull() const;
    unsigned filePacketsDelivered() const noexcept;
    bool fileReplayActive() const;
    void audioGeneration(std::uint64_t) noexcept;
    bool inputInFlight() const noexcept;
    void setSettling(bool value) noexcept { settling.store(value, std::memory_order_release); }
    bool inputFailed() const noexcept;
    void markInterrupted() noexcept { interruptions.fetch_add(1); }
    std::uint64_t interruption() const noexcept {
        const auto ticket = interruptions.load();
        return ticket == acknowledged.load() ? 0 : ticket;
    }
    bool acknowledge(std::uint64_t ticket) noexcept;
    bool hasPendingInput() const noexcept;
    void finishReplay(std::uint64_t ticket) noexcept;
    bool popInput(Packet&) noexcept;
    bool directInputSelected() const noexcept;
    bool hostInput(const std::uint8_t*, unsigned) noexcept;
    struct Frame {
        std::array<std::uint8_t, u110::maxSysExPacketBytes> bytes{};
        unsigned size = 0;
    };
    // Audio owner only. Returned frame remains valid until the next byte.
    const Frame* outputByte(std::uint8_t, std::uint64_t) noexcept;
    std::uint64_t inputEpoch() const noexcept;
    void hostOverflow() noexcept;
    void inputRejected() noexcept;

  private:
    std::atomic<bool> settling{false};
    std::atomic<std::uint64_t> interruptions{0}, acknowledged{0};
    struct Impl;
    std::unique_ptr<Impl> impl;
};
