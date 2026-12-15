// D-20 streaming replacement. Retains six pending data bytes, never a full SysEx.
class BytestreamToUMPDispatcher
{
public:
    BytestreamToUMPDispatcher (uint8_t targetGroup, PacketProtocol pp, int)
        : converter (pp), group (targetGroup) {}
    void reset() { extractor.reset(); converter.reset(); size = 0; active = false; }
    PacketProtocol getProtocol() const { return converter.getProtocol(); }
    size_t getU110PendingSysexBytes() const { return size; }

    template <typename Callback>
    void dispatch (Span<const std::byte> bytes, double timestamp, Callback&& callback)
    {
        const auto send = [&] (const PacketX2& packet)
        {
            callback (View (packet.data()), timestamp);
        };
        const auto flush = [&]
        {
            if (size != 0)
            {
                send (Factory::makeSysExContinue (group, { storage.data(), size }));
                size = 0;
            }
        };
        extractor.push (bytes, [&] (SysexExtractorCallbackKind kind, Span<const std::byte> chunk)
        {
            if (kind == SysexExtractorCallbackKind::notSysex)
            {
                Conversion::toMidi1 ({ group, chunk }, [&] (const View& view)
                {
                    converter.convert (view, [&] (const View& v) { callback (v, timestamp); });
                });
                return;
            }
            for (const auto byte : chunk)
            {
                if (byte == std::byte { 0xf0 })
                {
                    size = 0;
                    active = true;
                    // Report F0 even when it is the only byte in an OS callback.
                    send (Factory::makeSysExStart (group, { storage.data(), 0 }));
                }
                else if (byte == std::byte { 0xf7 })
                {
                    if (active)
                        send (Factory::makeSysExEnd (group, { storage.data(), size }));
                    size = 0;
                    active = false;
                }
                else if (active)
                {
                    storage[size++] = byte;
                    if (size == storage.size())
                        flush();
                }
            }
            if (kind == SysexExtractorCallbackKind::ongoingSysex)
                flush();
            else
            {
                // Never fabricate an end for a truncated input. The next start
                // or channel status interrupts the downstream partial message.
                size = 0;
                active = false;
            }
        });
    }

private:
    BytestreamSysexExtractor extractor;
    GenericUMPConverter converter;
    std::array<std::byte, 6> storage{};
    size_t size = 0;
    bool active = false;
    uint8_t group{};
};
