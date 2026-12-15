// D-20 adapter integration, AGPL-3.0. Inserted in namespace juce in the
// private JUCE 8.0.15 build copy. No firmware bytes or OS input handles.
class U110BoundedSysex
{
public:
    static constexpr size_t maximum = 266;
    void reset() { size = 0; state = State::idle; }
    size_t pendingBytes() const { return size; }
    void setClockForTesting (std::function<double()> clock) { testClock = std::move (clock); }

    template <typename Error>
    void fail (const char* reason, Error&& error)
    {
        size = 0;
        state = State::discard;
        error (reason);
    }

    template <typename Complete, typename Progress, typename Error>
    void feed (SysexExtractorCallbackKind kind, Span<const std::byte> bytes,
               double timestamp, Complete&& complete, Progress&& progress, Error&& error)
    {
        const auto now = testClock ? testClock() : Time::getMillisecondCounterHiRes() * 0.001;
        if (state == State::active && now - lastProgress >= 5.0)
            fail ("Incomplete SysEx timed out before F7 (5 seconds)", error);

        if (kind == SysexExtractorCallbackKind::notSysex)
        {
            if (state == State::active && ! bytes.empty() && bytes.front() < std::byte { 0xf8 })
                fail ("Incoming SysEx interrupted before F7", error);
            complete (bytes, timestamp);
            return;
        }

        const auto start = ! bytes.empty() && bytes.front() == std::byte { 0xf0 };
        if (start)
        {
            if (state == State::active)
                fail ("Incoming SysEx interrupted by a new F0", error);
            size = 0;
            state = State::active;
            started = timestamp;
        }

        if (state != State::active)
        {
            if (state != State::discard)
                fail ("Malformed or orphan SysEx continuation", error);
            return;
        }

        const auto last = kind == SysexExtractorCallbackKind::lastSysex;
        if (last && (bytes.empty() || bytes.back() != std::byte { 0xf7 }))
        {
            fail ("Incoming SysEx interrupted before F7", error);
            return;
        }

        // Check before copying. An unfinished frame must leave room for F7.
        if (bytes.size() > maximum - size || (! last && size + bytes.size() >= maximum))
        {
            fail ("Incoming SysEx exceeds the 266-byte assembly limit", error);
            return;
        }

        if (! bytes.empty())
            std::copy (bytes.begin(), bytes.end(), storage.begin() + (ptrdiff_t) size);
        size += bytes.size();
        if (! bytes.empty())
            lastProgress = now;
        const Span<const std::byte> assembled { storage.data(), size };
        if (last)
        {
            complete (assembled, started);
            reset();
        }
        else if (! bytes.empty())
        {
            progress (assembled, started);
        }
    }

private:
    enum class State { idle, active, discard };
    std::array<std::byte, maximum> storage{};
    size_t size = 0;
    State state = State::idle;
    double started = 0, lastProgress = 0;
    std::function<double()> testClock;
};
