#include <juce_audio_devices/juce_audio_devices.h>
#include "../src/playback_limits.h"
static_assert(juce::U110BoundedSysex::maximum == u110::maxSysExPacketBytes);
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
// Real prepared-JUCE parsers, not a mock of the adapter's complete-frame API.
inline void juceSysexBoundaryTest() {
    namespace ump = juce::universal_midi_packets;
    struct Receiver : juce::MidiInputCallback {
        std::vector<std::vector<juce::uint8>> frames;
        std::vector<juce::String> errors;
        unsigned partials = 0, realtime = 0, largestPartial = 0;
        void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
            if (m.isSysEx())
                frames.emplace_back(m.getRawData(), m.getRawData() + m.getRawDataSize());
            else if (m.getRawDataSize() == 1 && m.getRawData()[0] >= 0xf8)
                ++realtime;
        }
        void handlePartialSysexMessage(juce::MidiInput*, const juce::uint8*, int n, double) override {
            ++partials;
            largestPartial = std::max(largestPartial, unsigned(n));
            check(n > 0 && n < 266, "pre-adapter partial crossed the fixed assembly bound");
        }
        void handleSysexInputError(juce::MidiInput*, const juce::String& reason) override {
            errors.push_back(reason);
        }
    };
    const auto frame = [](unsigned n) {
        std::vector<juce::uint8> b(n);
        for (unsigned i = 1; i + 1 < n; ++i)
            b[i] = juce::uint8((i * 17) & 127);
        b.front() = 0xf0;
        b.back() = 0xf7;
        return b;
    };

    // Exact limits through JUCE's generic byte concatenator; the constructor's
    // initial buffer request must not select an unbounded allocation anymore.
    for (unsigned size : {3u, 20u, 256u, 267u, 266u, 265u, 8193u}) {
        Receiver receiver;
        juce::MidiDataConcatenator input(1 << 24);
        auto bytes = frame(size);
        for (unsigned i = 0; i < size; ++i) {
            input.pushMidiData(bytes.data() + i, 1, 0.0, (juce::MidiInput*)nullptr, receiver);
            check(input.getU110PendingSysexBytes() < 266, "byte concatenator retained oversized assembly");
        }
        if (size <= 266)
            check(receiver.frames == std::vector<std::vector<juce::uint8>>{bytes} && receiver.errors.empty(),
                  "valid boundary frame changed in JUCE concatenator");
        else
            check(receiver.frames.empty() && receiver.errors.size() == 1,
                  "oversized JUCE byte stream escaped or lacked diagnostic");
    }
    // The complete legacy-OS -> streaming UMP -> native callback path.
    for (unsigned chunk : {1u, 2u, 5u, 6u, 7u, 31u, 1024u, 8192u}) {
        Receiver receiver;
        ump::BytestreamToUMPDispatcher source(0, ump::PacketProtocol::MIDI_1_0, 266);
        ump::ToBytestreamConverter sink(266);
        sink.translator.setU110SysexCallbacks(
            [&](const juce::uint8* b, int n, double t) {
                receiver.handlePartialSysexMessage(nullptr, b, n, t);
            },
            [&](const char* e) { receiver.handleSysexInputError(nullptr, e); });
        const auto push = [&](const std::vector<juce::uint8>& data) {
            for (size_t offset = 0; offset < data.size();) {
                auto count = std::min(size_t(chunk), data.size() - offset);
                source.dispatch({reinterpret_cast<const std::byte*>(data.data() + offset), count}, 0.0,
                                [&](const ump::View& packet, double time) {
                                    sink.convert(packet, time, [&](ump::BytesOnGroup b, double stamp) {
                                        receiver.handleIncomingMidiMessage(
                                            nullptr,
                                            juce::MidiMessage(b.bytes.data(), int(b.bytes.size()), stamp));
                                    });
                                });
                check(source.getU110PendingSysexBytes() <= 6 &&
                          sink.translator.getU110PendingSysexBytes() < 266,
                      "native boundary storage exceeded its bound");
                offset += count;
            }
        };
        const auto good = frame(266);
        auto interleaved = good;
        interleaved.insert(interleaved.begin() + 33, 0xf8);
        interleaved.insert(interleaved.begin() + 89, 0xff);
        push(interleaved);
        check(receiver.frames == std::vector<std::vector<juce::uint8>>{good} && receiver.realtime == 2 &&
                  receiver.errors.empty() && receiver.partials > 0,
              "fragmentation/realtime changed native SysEx bytes or hid partial progress");
        receiver.frames.clear();
        push(frame(262144));
        check(receiver.frames.empty() && receiver.errors.size() == 1,
              "large native flood reached callback or failed silently");
        sink.reset();
        receiver.errors.clear();
        push(frame(11));
        check(receiver.frames == std::vector<std::vector<juce::uint8>>{frame(11)} && receiver.errors.empty(),
              "native assembly failed to recover at next F0 after reset");
        receiver.frames.clear();
        push({0xf0, 0x41, 1});
        check(receiver.partials > 0 && sink.translator.getU110PendingSysexBytes() == 3,
              "unterminated native input did not report progress");
        sink.reset(); // Client reset while shared legacy source still holds F0.
        push(frame(13));
        check(receiver.frames == std::vector<std::vector<juce::uint8>>{frame(13)},
              "reset/replay reused old shared-source partial bytes");
        receiver.frames.clear();
        push({0xf0, 0x41, 1, 0x90, 60, 100});
        check(receiver.frames.empty() && !receiver.errors.empty(),
              "channel status interrupted native SysEx without diagnosis");
    }
    // Native UMP backend: deadline uses monotonic receive time, not a sender's
    // timestamp. Malformed packet count/status/data must never enter extraction.
    Receiver receiver;
    ump::ToBytestreamConverter input(266);
    double now = 0;
    input.translator.setU110ClockForTesting([&] { return now; });
    input.translator.setU110SysexCallbacks(
        [&](const juce::uint8* b, int n, double t) { receiver.handlePartialSysexMessage(nullptr, b, n, t); },
        [&](const char* e) { receiver.handleSysexInputError(nullptr, e); });
    const auto send = [&](const ump::PacketX2& packet) {
        input.convert(ump::View(packet.data()), 1e9, [&](ump::BytesOnGroup b, double t) {
            receiver.handleIncomingMidiMessage(nullptr,
                                               juce::MidiMessage(b.bytes.data(), int(b.bytes.size()), t));
        });
    };
    const std::array<std::byte, 2> data{std::byte{0x41}, std::byte{1}};
    send(ump::Factory::makeSysExStart(0, data));
    const auto partialCount = receiver.partials;
    now = 4;
    send(ump::Factory::makeSysExContinue(0, {data.data(), 0}));
    check(receiver.partials == partialCount, "empty native packets extended the idle partial deadline");
    now = 5;
    send(ump::Factory::makeSysExEnd(0, {data.data(), 0}));
    check(receiver.frames.empty() && receiver.errors.size() == 1 &&
              receiver.errors[0].contains("timed out") && input.translator.getU110PendingSysexBytes() == 0,
          "native UMP timeout ignored monotonic clock or emitted stale data");
    for (const ump::PacketX2 packet :
         {ump::PacketX2{0x30070000, 0}, ump::PacketX2{0x30400000, 0}, ump::PacketX2{0x30018000, 0}}) {
        input.reset();
        receiver.errors.clear();
        send(packet);
        check(receiver.errors.size() == 1 && receiver.errors[0].contains("Malformed") &&
                  receiver.frames.empty(),
              "malformed UMP length/status/data escaped boundary validation");
    }
    input.reset();
    receiver.errors.clear();
    send(ump::Factory::makeSysExContinue(0, data));
    check(receiver.errors.size() == 1 && receiver.frames.empty(),
          "orphan UMP continuation was not diagnosed");
}

} // namespace
int main() {
    try {
        juceSysexBoundaryTest();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << "\n";
        return 1;
    }
}
