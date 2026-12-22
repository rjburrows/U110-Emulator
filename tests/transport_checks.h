// Included inside shell_test.cpp's test namespace, after syntheticRomHooks().
void transportChecks() {
    DeferredMidi queue;
    constexpr std::uint8_t on[]{0x90,60,99}, off[]{0x80,60,0}, frame[]{0xf0,0x41,0xf7};
    queue.append(7, 1, on, 3, 12);
    queue.advance(64);
    queue.append(7, 1, frame, 3, 2);
    queue.append(7, 2, frame, 3, 4);
    queue.append(7, 2, off, 3, 27);
    std::vector<int> offsets;
    queue.replay(2, 79, [&](auto, int, int at) { offsets.push_back(at); });
    check(offsets == std::vector<int>{12,68,79} && queue.empty(),
          "Deferred positions span blocks, obey live ordering and skip pre-reset SysEx");
    queue.append(7, 2, on, 3, 0);
    check(!queue.discardStale(7) && queue.discardStale(8) && queue.empty(), "Generation isolation");
    for (bool withTransfer : {false,true}) {
        if (withTransfer)
            queue.append(8, 2, frame, 3, 0);
        auto result = DeferredMidi::Result::accepted;
        for (int i = 0; i < 4096 && result == DeferredMidi::Result::accepted; ++i)
            result = queue.append(8, 2, on, 3, i);
        check(queue.empty() && result == (withTransfer ? DeferredMidi::Result::sysexOverflow
                                                      : DeferredMidi::Result::midiOverflow),
              "Bounded overflow discards the entire batch and identifies interrupted transfers");
    }
    HostMidiStorage storage;
    juce::MidiBuffer output;
    storage.stage()->addEvent(frame,3,0);
    storage.reset();
    check(storage.stage()->isEmpty(), "Reset discards the previous firmware's staged output");
    for (int round = 0; round < 4; ++round) {
        storage.replenish();
        for (int slot = 0; slot < 2; ++slot) {
            juce::MidiBuffer cold;
            check(storage.acquire(cold), "Preallocated storage available");
            auto* before = cold.data.getRawDataPointer();
            std::array<juce::uint8,u110::maxSysExPacketBytes> full{};
            full.front() = 0xf0;
            full.back() = 0xf7;
            for (unsigned i = 0; i <= u110::packetQueueCapacity; ++i)
                cold.addEvent(full.data(), int(full.size()), 0);
            const juce::uint8 shortest[]{0xf0,0xf7};
            for (unsigned i = 0; i < HostMidiStorage::drainLimit / 2; ++i)
                cold.addEvent(shortest, 2, 1);
            check(before == cold.data.getRawDataPointer() && std::size_t(cold.data.size()) == HostMidiStorage::reserve,
                  "Worst-case paused bank and live output fit without growing the host buffer");
        }
        check(!storage.acquire(output), "Exhausted pool never allocates on demand");
    }
    U110Processor p(nullptr, {}, syntheticRomHooks());
    check(p.session.request(fixturePath("fixture")) && settled(p).loaded, "Overflow fixture loaded");
    p.prepareToPlay(48000, 128);
    juce::AudioBuffer<float> block(2,128);
    p.processBlock(block,output);
    // Simulate a missed host block immediately before an actual firmware reload.
    {
        std::promise<void> held, resume;
        auto owner = std::async(std::launch::async, [&] {
            ProcessorHandoverTest::hold(p, held, resume.get_future());
        });
        held.get_future().wait();
        output.addEvent(on, 3, 24);
        p.processBlock(block, output);
        resume.set_value();
        owner.get();
        check(p.session.request(fixturePath("next-firmware")) && settled(p).loaded,
              "Load a different firmware generation before replay");
        p.processBlock(block, output);
        check(p.diagnostics.staleBatches.load() == 1 && p.midiActivity.snapshot().all == 0,
              "No old note reaches the replacement session");
    }
    std::promise<void> locked, release;
    auto worker = std::async(std::launch::async, [&] {
        ProcessorHandoverTest::hold(p,locked,release.get_future());
    });
    locked.get_future().wait();
    std::array<juce::uint8,300> oversized{};
    oversized.front() = 0xf0;
    oversized.back() = 0xf7;
    output.addEvent(oversized.data(), int(oversized.size()), 0);
    p.processBlock(block, output);
    release.set_value();
    worker.get();
    check(p.diagnostics.sysexOverflows.load() == 1 && !p.nativeSysex.hostInput(frame,3),
          "An interrupted host transfer stays blocked until reset");
    p.nativeSysex.resetInput();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!p.nativeSysex.hostInput(frame,3)) {
        check(std::chrono::steady_clock::now() < deadline, "Reset re-enables host traffic");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void endurance(const char* folder, int rounds) {
    check(rounds > 0 && rounds <= 10000, "Invalid endurance duration");
    const auto baseline = performance::residentMiB();
    double warmed = -1;
    for (int pass = 0; pass < rounds; ++pass) {
        U110Processor p;
        check(p.session.request(folder) && settled(p).loaded, "Endurance load");
        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        for (int rate : {44100,48000,96000}) {
            p.setNonRealtime(rate == 96000);
            p.prepareToPlay(rate, 512);
            juce::AudioBuffer<float> audio(2,512);
            juce::MidiBuffer midi;
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
            unsigned replies = 0;
            for (int i = 0; i < 512; ++i) {
                const int frames = 32 << (i % 5);
                audio.setSize(2,frames,false,false,true);
                midi.clear();
                if (i == 0)
                    midi.addEvent(juce::MidiMessage::programChange(16,pass % 8),0);
                if (i == 200) {
                    // Factory device ID 16, temporary patch RQ1.
                    constexpr juce::uint8 rq[]{0xf0,0x41,15,0x23,0x11,1,1,0,0,2,0,124,0xf7};
                    midi.addEvent(rq, int(sizeof(rq)), 0);
                }
                if (i == 128)
                    editor.reset();
                if (i == 256)
                    editor.reset(p.createEditor());
                if (i > 64 && i % 32 == 0)
                    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),1);
                if (i > 96 && i % 32 == 16)
                    midi.addEvent(juce::MidiMessage::noteOff(1,60),frames-1);
                p.processBlock(audio,midi);
                for (const auto event : midi)
                    if (event.numBytes == 138 && event.data[4] == 0x12)
                        ++replies;
                check(!p.session.audioFault() && std::isfinite(audio.getMagnitude(0,frames)),
                      "Endurance render stays healthy");
            }
            check(replies == 2, "Exactly two host DT1 replies per temporary patch request");
            editor.reset();
            p.releaseResources();
            p.setStateInformation(saved.getData(),int(saved.getSize()));
            check(settled(p).loaded, "Restore between device changes");
        }
        check(!p.diagnostics.deferredOverflows && !p.diagnostics.bufferGrowths, "No queue or buffer failures");
        const double rss = performance::residentMiB();
        if (pass == 2) warmed = rss;
        if (pass > 2 && warmed >= 0 && rss >= 0)
            check(rss - warmed < 32., "Resident memory grew by 32 MiB after warm-up");
        std::cout << "cycle " << pass+1 << " RSS change MiB " << performance::residentMiB()-baseline << std::endl;
    }
}
