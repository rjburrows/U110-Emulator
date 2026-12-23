#include "NativeSysexPorts.h"
#include "sysex_live.h"
#include <chrono>
#include <system_error>
#include <cstdio>

#include "MidiQueue.h"

namespace {
using u110::maxSysExPacketBytes;
using u110::packetQueueCapacity;
using Clock = std::chrono::steady_clock;
} // namespace
struct NativeSysexPorts::Impl final : juce::MidiInputCallback {
    struct RoutedFrame {
        Frame frame;
        std::uint64_t generation = 0, epoch = 0, captureEpoch = 0;
    };
    MidiActivity& activity;
    std::shared_ptr<MidiTransferBackend> backend;
    using PacketQueue = FixedQueue<Packet, packetQueueCapacity>;
    // One active MIDI connection calls the producer serially. The host or
    // idle audio owner consumes the queue and discards obsolete port epochs.
    PacketQueue directInput, fromHost;
    std::atomic<std::uint64_t> directReceived{0};
    // Published once by the replay worker and retained until both workers stop.
    std::unique_ptr<PacketQueue> fileQueue;
    std::atomic<PacketQueue*> publishedFileQueue{nullptr};
    FixedQueue<RoutedFrame, packetQueueCapacity> outgoing;
    RoutedFrame assembling;
    unsigned assemblingSize = 0;
    std::atomic<bool> stopping{false}, accepting{false}, outputReady{false}, safe{true};
    std::atomic<bool> directSelected{false};
    enum class PortFault {
        None,
        OpenFailed,
        Disconnected,
        Oversize,
        AssemblyError,
        Timeout,
        InvalidFrame,
        Overflow,
        FirmwareRejected,
        BackendError
    };
    std::atomic<PortFault> inputFault{PortFault::None}, outputFault{PortFault::None};

    bool inputFailed() const noexcept {
        return inputFault.load(std::memory_order_acquire) != PortFault::None;
    }
    bool outputFailed() const noexcept {
        return outputFault.load(std::memory_order_acquire) != PortFault::None;
    }

    static const char* faultMessage(PortFault fault, bool input) noexcept {
        switch (fault) {
        case PortFault::None:
            return "";
        case PortFault::OpenFailed:
            return input
                       ? "Could not open the selected MIDI input. Reconnect it or choose a different port."
                       : "Could not open the selected MIDI output. Reconnect it or choose a different port.";
        case PortFault::Disconnected:
            return input ? "MIDI input disconnected. Reconnect it, then Reset input."
                         : "MIDI output disconnected. Reconnect and reselect the output before repeating the "
                           "dump.";
        case PortFault::AssemblyError:
            return "Malformed direct SysEx. Stop the sender, then Reset input.";
        case PortFault::Timeout:
            return "Incomplete SysEx timed out before F7. Stop the sender, then Reset input.";
        case PortFault::Oversize:
            return input ? "Incoming SysEx frame exceeds 266 bytes. Stop the sender, then Reset input."
                         : "Firmware SysEx frame exceeds 266 bytes. Reselect MIDI output before repeating "
                           "the dump.";
        case PortFault::InvalidFrame:
            return "Invalid host SysEx frame. Stop the sender, then Reset input.";
        case PortFault::Overflow:
            return input ? "SysEx input queue overflow. Stop the sender, then Reset input."
                         : "SysEx output queue overflow. Reselect MIDI output before repeating the dump.";
        case PortFault::BackendError:
            return input ? "MIDI input error. Reselect the ports."
                         : "MIDI output error. Reselect the ports and repeat the transfer.";
        case PortFault::FirmwareRejected:
            return "The firmware could not accept SysEx input. Stop the sender, then Reset input.";
        }
        return "";
    }
    std::atomic<std::uint64_t> generation{0}, epoch{1}, inputEpoch{1};
    std::uint64_t configuration = 0;
    mutable std::mutex mutex;
    WorkerWake wake;
    WorkerWake* idleWake;
    View state;
    juce::String wantedIn, wantedOut;
    bool changed = false, reset = false;
    std::vector<std::uint8_t> replay;
    std::vector<std::uint16_t> frameLengths;
    juce::File pendingFile;
    ReplayReader readReplay;
    WorkerWake fileWake;
    std::thread fileWorker;
    enum class FileResult {
        None,
        Queued,
        Unreadable,
        Empty,
        TooLarge,
        TooMany,
        Start,
        End,
        Status,
        Oversize,
        Memory
    };
    static const char* fileMessage(FileResult result) {
        switch (result) {
        case FileResult::Unreadable:
            return "Cannot read SysEx file. Check access and try again.";
        case FileResult::Empty:
            return "SysEx file is empty.";
        case FileResult::TooLarge:
            return "SysEx file exceeds 1 MiB.";
        case FileResult::TooMany:
            return "SysEx file exceeds 8192 packets.";
        case FileResult::Start:
            return "Missing F0. Select a raw .syx file.";
        case FileResult::End:
            return "Incomplete SysEx packet. Missing F7.";
        case FileResult::Status:
            return "Unexpected MIDI status inside SysEx packet.";
        case FileResult::Oversize:
            return "SysEx file packet exceeds 266 bytes.";
        case FileResult::Memory:
            return "Insufficient memory for SysEx file playback.";
        case FileResult::Queued:
            return "SysEx file queued.";
        case FileResult::None:
            return "";
        }
        return "";
    }
    FileResult fileResult = FileResult::None;
    std::uint64_t replayGeneration = 0;
    std::size_t replayOffset = 0;
    std::size_t replayIndex = 0;
    std::vector<std::uint8_t> capture;
    bool captureOverflow = false;
    std::atomic<std::uint64_t> captureEpoch{1};
    std::atomic<unsigned> fileDelivered{0};
    std::atomic<std::uint64_t> completedReplay{0};
    std::atomic<std::uint64_t> replayId{0};
    std::uint64_t replayEpoch = 0; // Protected by mutex along with the replay data.
    bool fileReplayActive() const noexcept {
        return replayGeneration == generation.load() && replayEpoch == inputEpoch.load() && !inputFailed() &&
               completedReplay.load() != replayId;
    }
    // Worker-owned context survives the exception until the next view update.
    const char* operation = "open MIDI ports";
    std::array<char, 192> backendFailure{};
    std::thread worker;
    Impl(MidiActivity& indicators, std::shared_ptr<MidiTransferBackend> driver, WorkerWake* idle,
         ReplayReader reader)
        : activity(indicators), backend(driver ? std::move(driver) : makeCoreMidiBackend()), idleWake(idle),
          readReplay(reader ? std::move(reader) : readReplayFile), worker([this] { run(); }) {}
    ~Impl() override {
        stopping.store(true);
        wake.signal();
        fileWake.signal();
        worker.join();
        if (fileWorker.joinable())
            fileWorker.join();
    }
    // The MIDI callback publishes progress. The worker expires a silent sender
    // even when no more packets arrive and no editor is open.
    std::atomic<std::int64_t> partialDeadline{0};
    static std::int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    }
    void handleSysexInputError(juce::MidiInput*, const juce::String& reason) override {
        if (!accepting.load() || inputFailed())
            return;
        partialDeadline.store(0);
        inputFault.store(reason.contains("timed out") ? PortFault::Timeout
                         : reason.contains("exceeds") ? PortFault::Oversize
                                                      : PortFault::AssemblyError);
        wake.signal();
    }
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override {
        const auto portEpoch = inputEpoch.load(std::memory_order_acquire);
        if (!accepting.load(std::memory_order_acquire))
            return;
        const auto size = message.getRawDataSize();
        activity.observe(message.getRawData(), std::size_t(size));
        if (!message.isSysEx() || inputFailed())
            return;
        partialDeadline.store(0);
        if (size < 2 || unsigned(size) > maxSysExPacketBytes) {
            inputFault.store(PortFault::Oversize);
            wake.signal();
            return;
        }
        Packet packet;
        packet.size = unsigned(size);
        packet.generation = generation.load(std::memory_order_acquire);
        packet.epoch = portEpoch;
        if (!packet.generation || portEpoch != inputEpoch.load(std::memory_order_acquire))
            return;
        std::memcpy(packet.bytes.data(), message.getRawData(), std::size_t(size));
        if (directInput.push(packet)) {
            directReceived.fetch_add(1, std::memory_order_relaxed);
        } else {
            inputFault.store(PortFault::Overflow, std::memory_order_release);
            wake.signal();
        }
        if (idleWake)
            idleWake->signal();
    }
    void handlePartialSysexMessage(juce::MidiInput*, const juce::uint8* data, int bytes, double) override {
        if (!accepting.load() || inputFailed() || bytes <= 0)
            return;
        partialDeadline.store(nowMs() + 5000);
        activity.observe(data, std::size_t(bytes));
        if (unsigned(bytes) > maxSysExPacketBytes) {
            inputFault.store(PortFault::Oversize, std::memory_order_release);
            wake.signal();
        }
    }
    static FileResult describeFrames(const std::vector<std::uint8_t>& bytes,
                                     std::vector<std::uint16_t>& lengths) {
        if (bytes.empty())
            return FileResult::Empty;
        if (bytes.size() > fileLimit)
            return FileResult::TooLarge;
        for (std::size_t offset = 0; offset < bytes.size();) {
            const auto start = offset;
            if (lengths.size() == 8192)
                return FileResult::TooMany;
            if (bytes[offset++] != 0xf0)
                return FileResult::Start;
            while (offset < bytes.size() && bytes[offset] < 0x80) {
                if (offset - start >= maxSysExPacketBytes - 1)
                    return FileResult::Oversize;
                ++offset;
            }
            if (offset == bytes.size() || bytes[offset] == 0xf0)
                return FileResult::End;
            if (bytes[offset++] != 0xf7)
                return FileResult::Status;
            lengths.push_back(static_cast<std::uint16_t>(offset - start));
        }
        return FileResult::Queued;
    }
    void releaseReplay() {
        decltype(replay){}.swap(replay);
        decltype(frameLengths){}.swap(frameLengths);
        replayOffset = replayIndex = 0;
    }
    static std::vector<std::uint8_t> readReplayFile(const juce::File& file) {
        juce::FileInputStream stream(file);
        const auto length = stream.getTotalLength();
        if (!stream.openedOk() || length < 0)
            throw FileResult::Unreadable;
        if (!length)
            return {};
        if (length > juce::int64(fileLimit))
            throw FileResult::TooLarge;
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
        if (stream.read(bytes.data(), int(length)) != length)
            throw FileResult::Unreadable;
        return bytes;
    }

    void runFileWorker() {
        while (!stopping.load()) {
            juce::File file;
            std::uint64_t ticket = 0;
            {
                std::lock_guard<std::mutex> lock(mutex);
                std::swap(file, pendingFile);
                if (file != juce::File{} && fileReplayActive())
                    ticket = replayId;
            }
            if (!ticket) {
                fileWake.wait();
                continue;
            }

            std::vector<std::uint8_t> bytes;
            std::vector<std::uint16_t> lengths;
            auto result = FileResult::Unreadable;
            try {
                bytes = readReplay(file);
                result = describeFrames(bytes, lengths);
            } catch (FileResult error) {
                result = error;
            } catch (const std::bad_alloc&) {
                result = FileResult::Memory;
            } catch (...) {
                // The replay failed. Keep the live MIDI worker running.
            }
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (stopping.load() || ticket != replayId || !fileReplayActive())
                    continue;
                if (result == FileResult::Queued) {
                    replay = std::move(bytes);
                    frameLengths = std::move(lengths);
                } else {
                    completedReplay.store(ticket);
                }
                fileResult = result;
            }
            wake.signal();
        }
    }
    bool beginReplay() {
        if (fileReplayActive() || !generation.load() || inputFailed())
            return false;
        releaseReplay();
        fileResult = FileResult::None;
        replayEpoch = inputEpoch.load();
        replayGeneration = generation.load();
        ++replayId;
        return true;
    }
    void stopAcceptingInput() {
        accepting.store(false);
        completedReplay.store(replayId.load());
        inputEpoch.fetch_add(1); // Invalidate queued input and file replay.
    }
    void refillReplayQueue(std::string& message) {
        std::lock_guard<std::mutex> lock(mutex);
        if (fileResult != FileResult::None && (fileResult != FileResult::Queued || fileReplayActive()))
            message = fileMessage(fileResult);
        fileResult = FileResult::None;
        if (!replay.empty() && !fileReplayActive())
            releaseReplay();
        if (replayIndex < frameLengths.size() && !fileQueue) {
            fileQueue.reset(new (std::nothrow) PacketQueue);
            if (!fileQueue) {
                completedReplay.store(replayId.load());
                releaseReplay();
                message = "Insufficient memory for SysEx file playback.";
                return;
            }
            publishedFileQueue.store(fileQueue.get(), std::memory_order_release);
        }
        const auto initialIndex = replayIndex;
        while (replayIndex < frameLengths.size()) {
            Packet filePacket;
            filePacket.size = frameLengths[replayIndex];
            filePacket.generation = replayGeneration;
            filePacket.epoch = replayEpoch;
            filePacket.fromFile = true;
            if (replayIndex + 1 == frameLengths.size())
                filePacket.replayEnd = replayId;
            std::memcpy(filePacket.bytes.data(), replay.data() + replayOffset, filePacket.size);
            if (!fileQueue->push(filePacket))
                break;
            replayOffset += filePacket.size;
            ++replayIndex;
        }
        if (idleWake && replayIndex != initialIndex)
            idleWake->signal();
        if (!replay.empty() && replayIndex == frameLengths.size())
            releaseReplay();
    }

    struct PortRequest {
        bool reconfigure, resetInput;
        juce::String input, output;
        std::uint64_t serial;
    };

    PortRequest takePortRequest() {
        std::lock_guard<std::mutex> lock(mutex);
        PortRequest request{changed, reset, wantedIn, wantedOut, configuration};
        changed = reset = false;
        return request;
    }

    void closeInput(std::unique_ptr<MidiInputConnection>& input) {
        accepting.store(false, std::memory_order_release);
        operation = "close MIDI input";
        if (input)
            input->stop();
        input.reset();
    }

    void applyPortRequest(const PortRequest& request, std::unique_ptr<MidiInputConnection>& input,
                          std::unique_ptr<MidiOutputConnection>& output, Clock::time_point& nextSend,
                          std::string& message) {
        if (!request.reconfigure && !request.resetInput)
            return;
        closeInput(input);
        // Invalidate frames queued during the transition, before opening input.
        inputEpoch.fetch_add(1);
        partialDeadline.store(0);
        inputFault.store(PortFault::None);
        if (request.reconfigure) {
            outputReady.store(false);
            output.reset();
            epoch.fetch_add(1);
            outputFault.store(PortFault::None);
            nextSend = Clock::now();
        }
        operation = "open MIDI input";
        if (request.input.isNotEmpty())
            input = backend->openInput(request.input, this);
        operation = "open MIDI output";
        if (request.reconfigure && request.output.isNotEmpty())
            output = backend->openOutput(request.output);

        std::unique_lock<std::mutex> lock(mutex);
        if (request.serial != configuration)
            return;
        inputFault.store(request.input.isNotEmpty() && !input ? PortFault::OpenFailed : PortFault::None);
        accepting.store(bool(input) && !reset, std::memory_order_release);
        const bool startInput = input && !reset;
        if (request.reconfigure) {
            outputFault.store(request.output.isNotEmpty() && !output ? PortFault::OpenFailed
                                                                     : PortFault::None);
            outputReady.store(bool(output), std::memory_order_release);
            message = (inputFailed() || outputFailed())
                          ? "Could not open a selected MIDI port."
                          : "Ports ready. Use the original U-110 SysEx/bulk-dump menus.";
        } else {
            message = "Input reset. Replay the complete transfer.";
        }
        lock.unlock();
        operation = "start MIDI input";
        if (startInput)
            input->start();
    }

    // Worker only, under mutex. Grow on demand, capped at the file limit.
    void appendCapture(const RoutedFrame& pending) {
        if (pending.captureEpoch != captureEpoch.load() || captureOverflow)
            return;
        const auto& frame = pending.frame;
        if (capture.size() + frame.size > fileLimit) {
            captureOverflow = true;
            return;
        }
        if (!capture.capacity())
            capture.reserve(1024);
        if (capture.size() + frame.size > capture.capacity())
            capture.reserve(std::min(fileLimit, 2 * capture.capacity()));
        capture.insert(capture.end(), frame.bytes.begin(), frame.bytes.begin() + frame.size);
    }

    void run() {
        std::unique_ptr<MidiInputConnection> input;
        std::unique_ptr<MidiOutputConnection> output;
        std::uint64_t lastGeneration = 0, sent = 0;
        auto nextSend = Clock::now(), lastPorts = Clock::now();
        std::string message = "Select direct SysEx ports, then use the native U-110 menus.";
        while (!stopping.load()) {
            try {
                const auto request = takePortRequest();
                applyPortRequest(request, input, output, nextSend, message);
                const auto activeGeneration = generation.load(std::memory_order_acquire);
                if (activeGeneration != lastGeneration) {
                    lastGeneration = activeGeneration;
                    nextSend = Clock::now();
                }
                if (Clock::now() - lastPorts >= std::chrono::milliseconds(500)) {
                    lastPorts = Clock::now();
                    operation = "check MIDI input";
                    if (input && !backend->available(request.input, true)) {
                        closeInput(input);
                        inputFault.store(PortFault::Disconnected);
                    }
                    operation = "check MIDI output";
                    if (output && !backend->available(request.output, false)) {
                        outputReady.store(false);
                        output.reset();
                        outputFault.store(PortFault::Disconnected);
                    }
                }
                operation = "queue SysEx file";
                refillReplayQueue(message);
                RoutedFrame pending;
                for (unsigned i = 0;
                     i < packetQueueCapacity && (!outputReady.load() || Clock::now() >= nextSend) &&
                     outgoing.pop(pending);
                     ++i) {
                    const auto& frame = pending.frame;
                    bool send = false;
                    {
                        std::lock_guard<std::mutex> lock(mutex);
                        if (pending.generation != generation.load(std::memory_order_acquire))
                            continue;
                        operation = "capture MIDI output";
                        appendCapture(pending);
                        send = output && outputReady.load() && pending.epoch == epoch.load();
                    }
                    // Only this worker owns the connection. An in-flight send stays
                    // on the old route even if the UI selects a new one now.
                    if (send) {
                        operation = "send MIDI output";
                        output->send(juce::MidiMessage(frame.bytes.data(), int(frame.size)));
                        ++sent;
                        nextSend =
                            Clock::now() + std::chrono::microseconds(u110::midiPacketIntervalUs(frame.size));
                    }
                }
                auto expiry = partialDeadline.load();
                if (expiry && nowMs() >= expiry && partialDeadline.compare_exchange_strong(expiry, 0)) {
                    auto healthy = PortFault::None;
                    inputFault.compare_exchange_strong(healthy, PortFault::Timeout);
                }
                const auto inFault = inputFault.load(std::memory_order_acquire);
                const auto outFault = outputFault.load(std::memory_order_acquire);
                std::string status = inFault != PortFault::None ? faultMessage(inFault, true) : message;
                if (outFault != PortFault::None) {
                    if (inFault != PortFault::None)
                        status += " | ";
                    else
                        status.clear();
                    status += faultMessage(outFault, false);
                }
                if ((inFault == PortFault::BackendError || outFault == PortFault::BackendError) &&
                    backendFailure[0])
                    status = backendFailure.data();
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    state = {wantedIn,
                             wantedOut,
                             std::move(status),
                             bool(input) && accepting.load() && !changed,
                             bool(output) && outputReady.load() && !changed,
                             inFault != PortFault::None,
                             outFault != PortFault::None,
                             0,
                             sent};
                }
                auto deadline =
                    (input || output) ? lastPorts + std::chrono::milliseconds(500) : Clock::time_point::max();
                if (!outgoing.empty())
                    deadline = std::min(deadline, outputReady.load() ? nextSend : Clock::now());
                if (deadline == Clock::time_point::max())
                    wake.wait();
                else
                    wake.wait(std::max(
                        0,
                        int(std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count())));
            } catch (...) {
                try {
                    throw;
                } catch (const std::exception& error) {
                    std::snprintf(backendFailure.data(), backendFailure.size(),
                                  "Cannot %s. Reselect ports. %.110s", operation, error.what());
                } catch (...) {
                    std::snprintf(backendFailure.data(), backendFailure.size(), "Cannot %s. Reselect ports.",
                                  operation);
                }
                // Drop the failed route, retain capture and allow reconfiguration.
                accepting.store(false);
                outputReady.store(false);
                inputEpoch.fetch_add(1);
                epoch.fetch_add(1);
                input.reset();
                output.reset();
                inputFault.store(PortFault::BackendError);
                outputFault.store(PortFault::BackendError);
                // A new configuration may already be waiting.
                if (!stopping.load())
                    wake.wait(20);
            }
        }
        try {
            closeInput(input);
        } catch (...) {
            input.reset();
        }
        outputReady.store(false);
    }
};
NativeSysexPorts::NativeSysexPorts(MidiActivity& a, std::shared_ptr<MidiTransferBackend> b, WorkerWake* idle,
                                   ReplayReader reader)
    : impl(std::make_unique<Impl>(a, std::move(b), idle, std::move(reader))) {
}
NativeSysexPorts::~NativeSysexPorts() = default;
void NativeSysexPorts::configure(const juce::String& in, const juce::String& out) {
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->directSelected.store(in.isNotEmpty(), std::memory_order_release);
        impl->wantedIn = in;
        if (inputInFlight() || impl->inputFailed())
            markInterrupted();
        impl->wantedOut = out;
        impl->changed = true;
        ++impl->configuration;
        impl->stopAcceptingInput();
        impl->outputReady.store(false);
        impl->epoch.fetch_add(1); // Frames begun on the old output cannot cross ports.
        impl->state.input = in;
        impl->state.output = out;
        impl->state.inputOpen = false;
        impl->state.outputOpen = false;
    }
    impl->wake.signal();
}
void NativeSysexPorts::resetInput() {
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (inputInFlight() || impl->inputFailed())
            markInterrupted();
        impl->reset = true;
        impl->state.inputOpen = false;
        impl->stopAcceptingInput();
    }
    impl->wake.signal();
}
void NativeSysexPorts::setSafePacing(bool value) noexcept {
    impl->safe.store(value);
}
bool NativeSysexPorts::safePacing() const noexcept {
    return impl->safe.load();
}
NativeSysexPorts::View NativeSysexPorts::view() const {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto view = impl->state;
    view.received = impl->directReceived.load(std::memory_order_relaxed);
    return view;
}
void NativeSysexPorts::audioGeneration(std::uint64_t value) noexcept {
    if (impl->generation.load(std::memory_order_relaxed) == value)
        return;
    if (inputInFlight())
        markInterrupted();
    setSettling(false);
    impl->completedReplay.store(impl->replayId.load());
    impl->generation.store(0, std::memory_order_release);
    impl->assemblingSize = 0;
    impl->epoch.fetch_add(1, std::memory_order_acq_rel);
    impl->inputEpoch.fetch_add(1, std::memory_order_acq_rel);
    impl->directInput.discardPending();
    impl->generation.store(value, std::memory_order_release);
    impl->wake.signal();
}
bool NativeSysexPorts::inputFailed() const noexcept { return impl->inputFailed(); }
bool NativeSysexPorts::inputInFlight() const noexcept {
    return settling.load(std::memory_order_acquire) || impl->partialDeadline.load() || hasPendingInput() ||
           impl->completedReplay.load() != impl->replayId.load();
}
bool NativeSysexPorts::acknowledge(std::uint64_t ticket) noexcept {
    if (!ticket || ticket != interruption() || inputFailed() || inputInFlight())
        return false;
    auto previous = acknowledged.load();
    return previous < ticket && acknowledged.compare_exchange_strong(previous, ticket);
}
bool NativeSysexPorts::hasPendingInput() const noexcept {
    if (!impl->generation.load(std::memory_order_acquire))
        return false;
    const auto* fileQueue = impl->publishedFileQueue.load(std::memory_order_acquire);
    return !impl->directInput.empty() ||
           (!impl->inputFailed() && (!impl->fromHost.empty() || (fileQueue && !fileQueue->empty())));
}
void NativeSysexPorts::finishReplay(std::uint64_t ticket) noexcept {
    if (ticket && ticket == impl->replayId.load(std::memory_order_acquire))
        impl->completedReplay.store(ticket, std::memory_order_release);
}
bool NativeSysexPorts::popInput(Packet& packet) noexcept {
    const auto currentPacket = [&] {
        return !impl->inputFailed() && packet.epoch == impl->inputEpoch.load(std::memory_order_acquire) &&
               packet.generation == impl->generation.load(std::memory_order_acquire);
    };
    if (!impl->inputFailed())
        for (unsigned i = 0; i < packetQueueCapacity && impl->fromHost.pop(packet); ++i)
            if (currentPacket())
                return true;
    // Keep freeing the direct queue on fault. A reset can then accept new
    // packets without restarting or mutating the consumer's read cursor.
    for (unsigned i = 0; i < packetQueueCapacity && impl->directInput.pop(packet); ++i)
        if (currentPacket())
            return true;
    if (impl->inputFailed())
        return false;
    auto* fileQueue = impl->publishedFileQueue.load(std::memory_order_acquire);
    if (!fileQueue)
        return false;
    // One refill notification covers all obsolete packets drained in this call.
    bool consumed = false;
    for (unsigned i = 0; i < packetQueueCapacity && fileQueue->pop(packet); ++i) {
        consumed = true;
        if (currentPacket()) {
            impl->wake.signal();
            impl->fileDelivered.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
    }
    if (consumed)
        impl->wake.signal();
    return false;
}
bool NativeSysexPorts::directInputSelected() const noexcept {
    return impl->directSelected.load(std::memory_order_acquire);
}
bool NativeSysexPorts::hostInput(const std::uint8_t* bytes, unsigned size) noexcept {
    if (impl->inputFailed())
        return false;
    const auto generation = impl->generation.load(std::memory_order_acquire);
    if (!generation)
        return false;
    const auto reject = [&](Impl::PortFault fault) {
        impl->inputFault.store(fault);
        impl->wake.signal();
        return false;
    };
    if (!bytes || size < 2 || size > maxSysExPacketBytes || bytes[0] != 0xf0 || bytes[size - 1] != 0xf7)
        return reject(Impl::PortFault::InvalidFrame);
    Packet packet;
    packet.generation = generation;
    packet.epoch = impl->inputEpoch.load(std::memory_order_acquire);
    packet.size = size;
    std::memcpy(packet.bytes.data(), bytes, size);
    if (!impl->fromHost.push(packet))
        return reject(Impl::PortFault::Overflow);
    return true;
}
const NativeSysexPorts::Frame* NativeSysexPorts::outputByte(std::uint8_t byte,
                                                            std::uint64_t generation) noexcept {
    auto& pending = impl->assembling;
    auto& size = impl->assemblingSize;
    if (!generation || pending.generation != generation)
        size = 0;
    if (!generation || byte >= 0xf8)
        return nullptr;
    if (byte == 0xf0) {
        size = 0;
        pending.generation = generation;
        pending.epoch = impl->epoch.load(std::memory_order_acquire);
        pending.captureEpoch = impl->captureEpoch.load(std::memory_order_acquire);
    } else if (!size || (byte >= 0x80 && byte != 0xf7)) {
        size = 0;
        return nullptr;
    }
    if (size == pending.frame.bytes.size()) {
        size = 0;
        impl->outputFault.store(Impl::PortFault::Oversize);
        impl->outputReady.store(false);
        impl->wake.signal();
        return nullptr;
    }
    pending.frame.bytes[size++] = byte;
    if (byte != 0xf7)
        return nullptr;
    pending.frame.size = size;
    size = 0;
    if (!impl->outgoing.push(pending)) {
        impl->outputFault.store(Impl::PortFault::Overflow);
        impl->outputReady.store(false);
    }
    impl->wake.signal();
    return &pending.frame;
}
bool NativeSysexPorts::replayFile(std::vector<std::uint8_t> bytes) {
    const auto generation = impl->generation.load();
    const auto epoch = impl->inputEpoch.load();
    std::vector<std::uint16_t> lengths;
    if (Impl::describeFrames(bytes, lengths) != Impl::FileResult::Queued)
        return false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (generation != impl->generation.load() || epoch != impl->inputEpoch.load() || !impl->beginReplay())
            return false;
        impl->pendingFile = juce::File{};
        impl->replay = std::move(bytes);
        impl->frameLengths = std::move(lengths);
    }
    impl->wake.signal();
    return true;
}
bool NativeSysexPorts::queueReplayFile(const juce::File& file) {
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (file == juce::File{} || !impl->beginReplay())
            return false;
        try {
            if (!impl->fileWorker.joinable())
                impl->fileWorker = std::thread([worker = impl.get()] { worker->runFileWorker(); });
        } catch (const std::system_error&) {
            impl->completedReplay.store(impl->replayId);
            return false;
        }
        impl->pendingFile = file;
    }
    impl->fileWake.signal();
    return true;
}
void NativeSysexPorts::clearCapture() {
    std::vector<std::uint8_t> cleared;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->captureEpoch.fetch_add(1);
        impl->capture.swap(cleared);
        impl->captureOverflow = false;
    }
}
std::vector<std::uint8_t> NativeSysexPorts::capturedSysex() const {
    std::lock_guard<std::mutex> lock(impl->mutex);
    return impl->captureOverflow ? std::vector<std::uint8_t>{} : impl->capture;
}
std::size_t NativeSysexPorts::capturedSize() const {
    std::lock_guard<std::mutex> lock(impl->mutex);
    return impl->capture.size();
}
bool NativeSysexPorts::captureFull() const {
    std::lock_guard<std::mutex> lock(impl->mutex);
    return impl->captureOverflow;
}
unsigned NativeSysexPorts::filePacketsDelivered() const noexcept {
    return impl->fileDelivered.load(std::memory_order_relaxed);
}
bool NativeSysexPorts::fileReplayActive() const {
    if (impl->completedReplay.load() == impl->replayId.load())
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    return impl->fileReplayActive();
}
void NativeSysexPorts::inputRejected() noexcept {
    impl->inputFault.store(Impl::PortFault::FirmwareRejected, std::memory_order_release);
    impl->wake.signal();
}

std::uint64_t NativeSysexPorts::inputEpoch() const noexcept {
    return impl->inputEpoch.load(std::memory_order_acquire);
}
void NativeSysexPorts::hostOverflow() noexcept {
    impl->inputFault.store(Impl::PortFault::Overflow, std::memory_order_release);
    impl->wake.signal();
}
