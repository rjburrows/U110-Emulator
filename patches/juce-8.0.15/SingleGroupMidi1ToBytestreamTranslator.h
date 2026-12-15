// D-20 bounded assembly. Existing stateless UMP extraction stays upstream.
class SingleGroupMidi1ToBytestreamTranslator
{
public:
    explicit SingleGroupMidi1ToBytestreamTranslator (int) {}
    void reset() { extractor.reset(); assembly.reset(); }
    void setU110SysexCallbacks (std::function<void (const uint8*, int, double)> partial,
                              std::function<void (const char*)> error)
    {
        onPartial = std::move (partial);
        onError = std::move (error);
    }
    size_t getU110PendingSysexBytes() const { return assembly.pendingBytes(); }
    void setU110ClockForTesting (std::function<double()> clock) { assembly.setClockForTesting (std::move (clock)); }

    template <typename Callback>
    void dispatch (const View& packet, double time, Callback&& callback)
    {
        if (packet.size() == 2 && Utils::getMessageType (packet[0]) == Utils::MessageKind::sysex7)
        {
            const auto count = (packet[0] >> 16) & 15;
            const auto kind = (packet[0] >> 20) & 15;
            bool bad = count > 6 || kind > 3;
            const PacketX2 words { packet[0], packet[1] };
            const std::array<uint8_t, 6> data { words.getU8<2>(), words.getU8<3>(), words.getU8<4>(),
                                               words.getU8<5>(), words.getU8<6>(), words.getU8<7>() };
            for (size_t i = 0; i < jmin ((size_t) count, data.size()); ++i)
                bad = bad || data[i] >= 128;
            if (bad)
            {
                extractor.reset();
                assembly.fail ("Malformed SysEx7 packet", [&] (const char* reason) { if (onError) onError (reason); });
                return;
            }
        }
        extractor.dispatch (packet, time, [&] (SysexExtractorCallbackKind kind, Span<const std::byte> bytes)
        {
            assembly.feed (kind, bytes, time,
                [&] (Span<const std::byte> data, double stamp) { callback (BytesOnGroup { 0, data }, stamp); },
                [&] (Span<const std::byte> data, double stamp)
                {
                    if (onPartial)
                        onPartial (unalignedPointerCast<const uint8*> (data.data()), (int) data.size(), stamp);
                },
                [&] (const char* reason) { if (onError) onError (reason); });
        });
    }

private:
    SingleGroupMidi1ToBytestreamExtractor extractor;
    U110BoundedSysex assembly;
    std::function<void (const uint8*, int, double)> onPartial;
    std::function<void (const char*)> onError;
};
