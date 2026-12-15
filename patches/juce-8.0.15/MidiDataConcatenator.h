// D-20 bounded replacement; original JUCE copyright/license header is retained.
class MidiDataConcatenator
{
public:
    explicit MidiDataConcatenator (int) {}
    MidiDataConcatenator (MidiDataConcatenator&&) noexcept = default;
    MidiDataConcatenator& operator= (MidiDataConcatenator&&) noexcept = default;
    void reset() { extractor.reset(); assembly.reset(); }
    size_t getU110PendingSysexBytes() const { return assembly.pendingBytes(); }
    void setU110ClockForTesting (std::function<double()> clock) { assembly.setClockForTesting (std::move (clock)); }

    template <typename User, typename Callback>
    void pushMidiData (Span<const std::byte> bytes, double time, User* input, Callback& callback)
    {
        extractor.push (bytes, [&] (SysexExtractorCallbackKind kind, Span<const std::byte> chunk)
        {
            assembly.feed (kind, chunk, time,
                [&] (Span<const std::byte> data, double stamp)
                {
                    callback.handleIncomingMidiMessage (input, MidiMessage (data.data(), (int) data.size(), stamp));
                },
                [&] (Span<const std::byte> data, double stamp)
                {
                    callback.handlePartialSysexMessage (input, unalignedPointerCast<const uint8*> (data.data()), (int) data.size(), stamp);
                },
                [&] (const char* reason) { reportError (callback, input, reason, 0); });
        });
    }

    template <typename User, typename Callback>
    void pushMidiData (const void* data, int size, double time, User* input, Callback& callback)
    {
        if (size > 0)
            pushMidiData ({ static_cast<const std::byte*> (data), (size_t) size }, time, input, callback);
    }

private:
    template <typename Callback, typename User>
    static auto reportError (Callback& callback, User* input, const char* reason, int)
        -> decltype (callback.handleSysexInputError (input, String (reason)), void())
    {
        callback.handleSysexInputError (input, String (reason));
    }
    template <typename Callback, typename User>
    static void reportError (Callback&, User*, const char*, long) {}
    BytestreamSysexExtractor extractor;
    U110BoundedSysex assembly;
    JUCE_DECLARE_NON_COPYABLE (MidiDataConcatenator)
};
