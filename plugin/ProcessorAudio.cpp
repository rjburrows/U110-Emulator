#include "PluginProcessor.h"
#include <cmath>
#include <chrono>
namespace {
using Clock = std::chrono::steady_clock;
constexpr int idleQuantumMs = 2;
constexpr int hostIdleMs = 250;

constexpr int idleTailMs = 1500;
// Give a quiet host one short settling period. Panel, voice and wire
// activity still extend the full firmware service window.
constexpr int quietGraceMs = 100;
// Release the renderer every eight frames so returning DAWs compete with shorter slices.
constexpr int idleSliceFrames = 8;
} // namespace
void U110Processor::clearTransport(std::uint64_t generation) {
    deferredMidi.clear();
    auxiliaryLayout.store(0);
    audition.store(false);
    resetFirmwareGeneration(0);
    if (generation)
        resetFirmwareGeneration(generation);
    dryOutputsAvailable.store(false);
    lastHostBlock.store(millisecondsNow(), std::memory_order_release);
}
void U110Processor::resetFirmwareGeneration(std::uint64_t generation) {
    sysexGeneration = generation;
    nativeSysex.audioGeneration(generation);
    auditionRemaining = 0;
    sysexRemaining = 0;
    replayTicket = 0;
    transferInProgress = false;
    hostFrameCount = backlogCount = 0;
    outputStorage.reset();
    publishedGeneration.store(generation, std::memory_order_release);
}
void U110Processor::prepareToPlay(double rate, int maxBlockSize) {
    processorLayoutsChanged();
    const juce::ScopedLock lock(nativeLock);
    sampleRate = rate;
    diagnostics.rateHz = std::isfinite(rate) && rate > 0 && rate <= 384000 ? unsigned(rate) : 0;
    diagnostics.blockSize = unsigned(std::max(0, maxBlockSize));
    hostIdleThresholdMs = hostIdleMs;
    if (std::isfinite(rate) && rate >= 8000 && rate <= 384000) {
        const auto twoBlocksMs = std::int64_t(std::ceil(2000. * std::max(0, maxBlockSize) / rate));
        hostIdleThresholdMs = std::max<std::int64_t>(hostIdleMs, twoBlocksMs);
    }
    session.resetAudio();
    clearTransport();
    resetBeforeIdle = false;
    idleWake.signal();
}
void U110Processor::releaseResources() {
    const juce::ScopedLock lock(nativeLock);
    // Defer the reboot until prepare or the first idle operation that needs it.
    resetBeforeIdle = true;
    clearTransport(session.audioGeneration());
}
void U110Processor::idleLoop() {
    juce::AudioBuffer<float> scratch(2, idleSliceFrames);
    juce::MidiBuffer unused;
    std::int64_t serviceUntil = 0, checkedHost = -1;
    while (!stopIdle.load(std::memory_order_relaxed)) {
        outputStorage.replenish();
        const auto started = Clock::now();
        const auto now = millisecondsNow();
        const auto lastHost = lastHostBlock.load(std::memory_order_acquire);
        const auto threshold = hostIdleThresholdMs.load(std::memory_order_relaxed);
        const auto elapsed = now - lastHost;
        // A replacement can clear a fault. Input alone cannot revive a dead engine.
        const bool replacement = session.hasReplacement();
        const bool runnable = session.acceptsIdleInput(publishedGeneration.load(std::memory_order_acquire));
        if (!replacement && !runnable && checkedHost == lastHost) {
            serviceUntil = 0;
            idleWake.wait();
            continue;
        }
        const bool work = replacement ||
                          (runnable && (session.hasPanelWork() || nativeSysex.hasPendingInput() ||
                                        audition.load(std::memory_order_relaxed)));
        if (elapsed >= threshold && work)
            serviceUntil = now + idleTailMs;
        bool serviced = false, parked = false;
        // Always inspect at least one quantum after the last callback, even
        // if a delayed wake or a large host block exceeded the grace window.
        const bool needsQuantum = checkedHost != lastHost || elapsed < threshold + quietGraceMs;
        if (elapsed >= threshold && (now < serviceUntil || needsQuantum)) {
            for (int remaining = 0;;) {
                // A host prepare or callback can invalidate this wake before we
                // reach the lock. Avoid contending with its first live block.
                if (hostWaiting.load(std::memory_order_acquire) ||
                    lastHostBlock.load(std::memory_order_acquire) != lastHost)
                    break;
                const juce::ScopedTryLock lock(nativeLock);
                if (!lock.isLocked() || hostWaiting.load(std::memory_order_acquire) ||
                    now - lastHostBlock.load(std::memory_order_acquire) < hostIdleThresholdMs.load() ||
                    !std::isfinite(sampleRate) || sampleRate < 8000 || sampleRate > 384000)
                    break;
                if (resetBeforeIdle) {
                    if (!work) {
                        parked = true;
                        break;
                    }
                    session.requestIdleReset();
                    resetBeforeIdle = false;
                }
                if (session.idleResetInFlight())
                    break;
                if (!serviced)
                    remaining = juce::roundToInt(sampleRate * idleQuantumMs / 1000.);
                const int frames = std::min(remaining, idleSliceFrames);
                scratch.setSize(2, frames, false, false, true);
                processNativeBlock(scratch, unused, RenderOwner::IdleWorker);
                if (!session.audioGeneration() || (frames == remaining && session.audioFault())) {
                    checkedHost = lastHost;
                    serviceUntil = 0;
                    break;
                }
                if (transferInProgress || auditionRemaining || sysexRemaining || replayTicket ||
                    (frames == remaining && session.firmwareWorkPending()))
                    serviceUntil = now + idleTailMs;
                serviced = true;
                remaining -= frames;
                if (!remaining) {
                    checkedHost = lastHost;
                    break;
                }
            }
        }
        if (parked)
            idleWake.wait();
        else if (serviced)
            std::this_thread::sleep_until(started + std::chrono::milliseconds(idleQuantumMs));
        else if (elapsed < threshold)
            idleWake.wait(int(threshold - elapsed));
        else if (work || now < serviceUntil || checkedHost != lastHost ||
                 elapsed < threshold + quietGraceMs)
            idleWake.wait(15);
        else
            idleWake.wait();
    }
}
bool U110Processor::isBusesLayoutSupported(const BusesLayout& buses) const {
    if (!buses.inputBuses.isEmpty() || buses.outputBuses.size() != 7 ||
        buses.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const bool stereoAux = wrapperType == wrapperType_AudioUnit;
    for (int i = 1; i < 7; ++i) {
        const auto& output = buses.outputBuses[i];
        if (output.isDisabled() || output == juce::AudioChannelSet::mono())
            continue;
        if (!stereoAux || output != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}
// Logic may echo IAC traffic into the AU, including incomplete F0 events.
// Select one SysEx source before validation or deferred-buffer accounting.
// Leave host channel messages and direct/file input on their usual paths.
bool U110Processor::suppressHostSysEx(const juce::uint8* data, int size) const noexcept {
    return wrapperType == wrapperType_AudioUnit && size > 0 && data[0] == 0xf0 &&
           nativeSysex.directInputSelected();
}

void U110Processor::deferHostInput(const juce::MidiBuffer& midi, int frames) noexcept {
    ++diagnostics.deferredBlocks;
    const auto generation = publishedGeneration.load(std::memory_order_acquire);
    if (deferredMidi.discardStale(generation))
        ++diagnostics.staleBatches;
    const auto epoch = nativeSysex.inputEpoch();
    for (const auto event : midi) {
        if (event.numBytes <= 0 || suppressHostSysEx(event.data, event.numBytes))
            continue;
        const auto status = deferredMidi.append(generation, epoch, event.data, event.numBytes,
                                                std::clamp(event.samplePosition, 0, frames));
        if (status == DeferredMidi::Result::accepted)
            continue;
        ++diagnostics.deferredOverflows;
        if (status == DeferredMidi::Result::sysexOverflow) {
            ++diagnostics.sysexOverflows;
            nativeSysex.hostOverflow();
        }
        session.requestPanic();
        return;
    }
    deferredMidi.advance(frames);
}

void U110Processor::dispatchInput(const juce::uint8* bytes, int size) {
    if (size > 0 && bytes[0] == 0xf0)
        nativeSysex.hostInput(bytes, unsigned(size));
    else
        session.midiAudio(bytes, std::size_t(size));
}

void U110Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
    hostWaiting.store(true, std::memory_order_release);
    const auto started = Clock::now();
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(started.time_since_epoch()).count();
    if (now - lastHostBlock.exchange(now) >= hostIdleMs)
        idleWake.signal();
    const juce::ScopedTryLock lock(nativeLock);
    hostWaiting.store(false, std::memory_order_release);
    if (!lock.isLocked()) {
        deferHostInput(midi, audio.getNumSamples());
        midi.clear();
        audio.clear();
        return;
    }
    // A returning host can carry new note events in this block. Let those
    // events stay on the active engine if the idle reset is still building.
    if (session.idleResetInFlight())
        session.cancelIdleReset();
    processNativeBlock(audio, midi, RenderOwner::Host);
    const auto end = Clock::now();
    if (audio.getNumSamples() &&
        std::chrono::duration<double>(end - started).count() * sampleRate > audio.getNumSamples())
        diagnostics.lateBlocks.fetch_add(1, std::memory_order_relaxed);
    lastHostBlock.store(std::chrono::duration_cast<std::chrono::milliseconds>(end.time_since_epoch()).count(),
                        std::memory_order_release);
}
// Two bits per auxiliary. JUCE stores enabled output buses consecutively.
// Cache widths only: host buffer pointers change on every callback.
void U110Processor::processorLayoutsChanged() {
    unsigned layout = 0;
    for (int bus = 1; bus < getBusCount(false); ++bus)
        layout |= unsigned(getChannelCountOfBus(false, bus)) << (2 * (bus - 1));
    dryLayout.store(layout, std::memory_order_relaxed);
}
std::array<float*, 6> U110Processor::dryBusPointers(juce::AudioBuffer<float>& audio,
                                                    std::array<float*, 6>& stereoRight) const {
    std::array<float*, 6> pointers{};
    auto layout = dryLayout.load(std::memory_order_relaxed);
    int channel = 2;
    for (std::size_t index = 0; layout && index < pointers.size(); ++index, layout >>= 2) {
        const int channels = int(layout & 3u);
        if (!channels)
            continue;
        if (channel >= audio.getNumChannels())
            break;
        pointers[index] = audio.getWritePointer(channel);
        if (channels == 2 && channel + 1 < audio.getNumChannels())
            stereoRight[index] = audio.getWritePointer(channel + 1);
        channel += channels;
    }
    return pointers;
}
void U110Processor::processNativeBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi,
                                       RenderOwner owner) {
    const bool hostCallback = owner == RenderOwner::Host;
    juce::ScopedNoDenormals noDenormals;
    session.beginAudioBlock(&masterGain);
    const auto generation = session.audioGeneration();
    if (sysexGeneration != generation)
        resetFirmwareGeneration(generation);
    if (!hostCallback && !generation) {
        audio.clear();
        return;
    }
    if (audio.getNumChannels() < 2) {
        audio.clear();
        dryOutputsAvailable.store(false);
        for (const auto item : midi)
            midiActivity.observe(item.data, std::size_t(item.numBytes));
        midi.clear();
        return;
    }
    if (hostCallback) {
        for (int c = getTotalNumOutputChannels(); c < audio.getNumChannels(); ++c)
            audio.clear(c, 0, audio.getNumSamples());
    }
    if (audition.exchange(false) && session.auditionAudio(true)) {
        midiActivity.flashGlobal();
        auditionRemaining = int(sampleRate * 0.5);
    }
    std::array<float*, 6> stereoRight{};
    const auto dry = hostCallback ? dryBusPointers(audio, stereoRight) : std::array<float*, 6>{};
    const bool hasDryOutputs =
        std::any_of(dry.begin(), dry.end(), [](const auto* channel) { return channel != nullptr; });
    if (hostCallback) {
        unsigned layout = 0;
        for (std::size_t i = 0; i < dry.size(); ++i)
            if (dry[i])
                layout += stereoRight[i] ? 256u : 1u;
        auxiliaryLayout.store(layout, std::memory_order_relaxed);
        if (deferredMidi.discardStale(generation))
            ++diagnostics.staleBatches;
    }
    bool allDryValid = hasDryOutputs && audio.getNumSamples() > 0;
    const float gain = masterGain.load(std::memory_order_relaxed);
    int rendered = 0;
    const auto renderTo = [&](int end) {
        while (end > rendered) {
            startPendingSysEx();
            int count = auditionRemaining > 0 ? std::min(end - rendered, auditionRemaining) : end - rendered;
            if (sysexRemaining > 0)
                count = std::min(count, sysexRemaining);
            std::array<float*, 6> segmentDry{};
            if (hasDryOutputs)
                for (unsigned c = 0; c < dry.size(); ++c)
                    segmentDry[c] = dry[c] ? dry[c] + rendered : nullptr;
            bool valid = false;
            session.renderAudio(audio.getWritePointer(0) + rendered, audio.getWritePointer(1) + rendered,
                                std::size_t(count), sampleRate, gain,
                                hasDryOutputs ? segmentDry.data() : nullptr,
                                hasDryOutputs ? &valid : nullptr);
            allDryValid &= valid;
            rendered += count;
            advanceAudioTimers(count);
        }
    };
    const auto dispatchAt = [&](const juce::uint8* data, int size, int offset) {
        if (suppressHostSysEx(data, size))
            return;
        midiActivity.observe(data, std::size_t(size));
        renderTo(juce::jlimit(rendered, audio.getNumSamples(), offset));
        dispatchInput(data, size);
    };
    if (hostCallback && !deferredMidi.empty()) {
        int limit = std::max(0, audio.getNumSamples() - 1);
        for (const auto event : midi)
            if (!suppressHostSysEx(event.data, event.numBytes)) {
                limit = std::clamp(event.samplePosition, 0, limit);
                break;
            }
        deferredMidi.replay(nativeSysex.inputEpoch(), limit, dispatchAt);
    }
    for (const auto item : midi)
        dispatchAt(item.data, item.numBytes, item.samplePosition);
    renderTo(audio.getNumSamples());
    midi.clear();
    if (hostCallback) {
        for (std::size_t bus = 0; bus < stereoRight.size(); ++bus)
            if (stereoRight[bus])
                juce::FloatVectorOperations::copy(stereoRight[bus], dry[bus], audio.getNumSamples());
        dryOutputsAvailable.store(allDryValid, std::memory_order_relaxed);
    }
    session.publishNativeState();
    if (replayTicket) {
        if (session.audioFault()) {
            nativeSysex.inputRejected();
            replayTicket = 0;
        } else if (session.replayPublished(replayDeadline)) {
            nativeSysex.finishReplay(replayTicket);
            replayTicket = 0;
        }
    }
    drainFirmwareMidi(hostCallback ? &midi : nullptr, audio.getNumSamples() - 1);
}
void U110Processor::startPendingSysEx() {
    if (sysexRemaining > 0 || !nativeSysex.hasPendingInput())
        return;
    NativeSysexPorts::Packet packet;
    if (!nativeSysex.popInput(packet))
        return;
    const bool accepted = session.sysexAudio(packet.bytes.data(), packet.size);
    if (accepted)
        diagnostics.submitted.fetch_add(1, std::memory_order_relaxed);
    else
        nativeSysex.inputRejected();
    if (accepted && packet.fromFile) {
        midiActivity.flashGlobal();
        if (packet.replayEnd) {
            replayTicket = packet.replayEnd;
            replayDeadline = session.replayDeadline();
        }
    }
    const auto micros = double(packet.size) * 320. +
                        ((packet.fromFile || nativeSysex.safePacing()) ? u110::safeSysExGapMicroseconds : 0.);
    nativeSysex.setSettling(true);
    sysexRemaining = std::max(1, int(std::ceil(micros * sampleRate / 1000000.)));
}
void U110Processor::advanceAudioTimers(int frames) {
    if (sysexRemaining > 0) {
        sysexRemaining = std::max(0, sysexRemaining - frames);
        if (!sysexRemaining)
            nativeSysex.setSettling(false);
    }
    if (auditionRemaining <= 0)
        return;
    auditionRemaining -= frames;
    if (!auditionRemaining && session.auditionAudio(false))
        midiActivity.flashGlobal();
}
void U110Processor::drainFirmwareMidi(juce::MidiBuffer* hostOutput, int samplePosition) {
    // An idle bank is already in JUCE format. Hand it over with one swap.
    // If both live buffers are being recycled, retain frames in the fixed
    // overflow queue until a slot returns. Direct output and capture continue.
    const auto emit = [&](juce::MidiBuffer& output, const NativeSysexPorts::Frame& frame, int offset) {
        const auto* before = output.data.getRawDataPointer();
        if (!output.addEvent(frame.bytes.data(), int(frame.size), offset))
            ++diagnostics.hostSysExDrops;
        if (before != output.data.getRawDataPointer())
            ++diagnostics.bufferGrowths;
    };
    juce::MidiBuffer* destination = nullptr;
    bool attempted = false;
    const auto prepare = [&] {
        if (attempted)
            return;
        attempted = true;
        if (hostOutput) {
            if (outputStorage.acquire(*hostOutput))
                destination = hostOutput;
            else
                ++diagnostics.storageWaits;
            idleWake.signal();
        } else {
            destination = outputStorage.stage();
        }
        if (!destination)
            return;
        for (unsigned i = 0; i < backlogCount; ++i)
            emit(*destination, pendingOutput[i], 0);
        backlogCount = 0;
        if (hostOutput)
            hostFrameCount = 0;
    };
    if ((hostOutput && hostFrameCount) || backlogCount)
        prepare();
    transferInProgress = false;
    std::uint8_t byte = 0;
    for (unsigned i = 0; i < HostMidiStorage::drainLimit && session.takeMidiOut(byte); ++i) {
        transferInProgress = true;
        if (const auto* frame = nativeSysex.outputByte(byte, sysexGeneration)) {
            prepare();
            if (hostOutput && destination) {
                emit(*destination, *frame, std::max(0, samplePosition));
            } else if (hostFrameCount < hostFrameCapacity) {
                if (destination)
                    emit(*destination, *frame, 0);
                else
                    pendingOutput[backlogCount++] = *frame;
                ++hostFrameCount;
            } else {
                ++diagnostics.hostSysExDrops;
            }
        }
    }
}
