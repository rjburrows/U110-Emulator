#pragma once
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include "PluginProcessor.h"
#include <ctime>
#include <iostream>
#if JUCE_MAC
#include <mach/mach.h>
#elif JUCE_WINDOWS
#include <windows.h>
#include <psapi.h>
#endif

namespace performance {
inline double cpuSeconds() {
#if JUCE_WINDOWS
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        throw std::runtime_error("Cannot read process CPU time");
    auto ticks = [](FILETIME t) { return (std::uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return double(ticks(kernel) + ticks(user)) / 1.e7;
#else
    return double(std::clock()) / CLOCKS_PER_SEC;
#endif
}
inline double residentMiB() {
#if JUCE_MAC
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
        return double(info.resident_size) / 1048576.;
#elif JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS info{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info)))
        return double(info.WorkingSetSize) / 1048576.;
#endif
    return -1;
}

// Each invocation is isolated so allocator high water marks don't bias the next case.
inline void benchmark(char** argv) {
    using Clock = std::chrono::steady_clock;
    const int instances = std::stoi(argv[3]), rate = std::stoi(argv[4]), frames = std::stoi(argv[5]);
    const int parts = std::stoi(argv[6]), channels = std::stoi(argv[7]), iterations = std::stoi(argv[9]);
    const std::string editor = argv[8];
    if (instances < 1 || instances > 16 || rate < 8000 || rate > 192000 || frames < 1 || frames > 4096 ||
        (parts != 0 && parts != 1 && parts != 6) || (channels != 2 && channels != 8) ||
        (editor != "open" && editor != "hidden" && editor != "closed") || iterations < 1 || iterations > 1000000)
        throw std::runtime_error("Invalid benchmark configuration");
    const auto initial = residentMiB();
    std::vector<std::unique_ptr<U110Processor>> processors;
    std::vector<std::unique_ptr<juce::AudioProcessorEditor>> editors;
    for (int i = 0; i < instances; ++i) {
        auto& p = *processors.emplace_back(std::make_unique<U110Processor>());
        auto layout = p.getBusesLayout();
        if (channels == 8)
            for (int bus = 1; bus <= 6; ++bus)
                layout.outputBuses.set(bus, juce::AudioChannelSet::mono());
        if (!p.setBusesLayout(layout) || !p.session.request(argv[2]))
            throw std::runtime_error("Cannot configure benchmark");
    }
    for (auto& p : processors) {
        const auto deadline = Clock::now() + std::chrono::seconds(120);
        while (p->session.view().busy && Clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!p->session.view().loaded || p->session.view().busy)
            throw std::runtime_error("ROM load failed");
        p->prepareToPlay(rate, frames);
        if (editor != "closed") {
            auto& e = *editors.emplace_back(p->createEditor());
            e.addToDesktop(juce::ComponentPeer::windowIsTemporary);
            e.setVisible(true);
            if (editor == "hidden")
                e.setVisible(false);
            else if (!e.isShowing())
                throw std::runtime_error("A display is required for open-editor measurements");
        }
    }
    juce::AudioBuffer<float> audio(channels, frames);
    juce::MidiBuffer midi;
    midi.ensureSize(512);
    const int keys[] = {1, 2, 3, 4, 5, 10};
    auto render = [&](bool select, int action) {
        for (auto& p : processors) {
            midi.clear();
            if (select && parts == 6)
                midi.addEvent(juce::MidiMessage::programChange(16, 59), 0);
            if (action)
                for (int i = 0; i < parts; ++i) {
                    const int ch = keys[i], note = ch == 10 ? 36 : 60;
                    midi.addEvent(action > 0 ? juce::MidiMessage::noteOn(ch, note, juce::uint8(100))
                                             : juce::MidiMessage::noteOff(ch, note), 0);
                }
            p->processBlock(audio, midi);
            if (p->session.audioFault())
                throw std::runtime_error("Playback fault during benchmark");
        }
    };
    for (int i = 0; i < rate / 5; i += frames)
        render(i == 0, 0);
    for (int i = 0; i < rate / 20; i += frames)
        render(false, i == 0 ? 1 : 0);
    if (std::string(argv[1]) == "--idle-benchmark") {
        const auto measureIdle = [&](const char* mode, int action) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2000));
            const auto start = Clock::now();
            const auto cpu = cpuSeconds();
            for (auto& p : processors) {
                if (action == 1) {
                    p->session.panelButton(2,true);
                    p->session.panelButton(2,false);
                } else if (action == 2) {
                    p->requestAudition();
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const auto used = cpuSeconds()-cpu;
            const auto deferrals = [&] {
                unsigned count = 0;
                for (auto& p : processors) count += p->diagnostics.deferredBlocks.load();
                return count;
            };
            const auto before = deferrals();
            const auto restart = Clock::now();
            render(false,0);
            const auto us = std::chrono::duration<double,std::micro>(Clock::now()-restart).count();
            const auto deferred = deferrals() - before;
            // A deferred callback is silent. Measure the next scheduled callback separately.
            auto resumed = us;
            if (deferred) {
                std::this_thread::sleep_until(restart + std::chrono::duration<double>(double(frames)/rate));
                render(false,0);
                resumed = std::chrono::duration<double,std::micro>(Clock::now()-restart).count();
                if (deferrals() != before + deferred)
                    resumed = -1;
            }
            std::cout << "IDLE," << instances << ',' << frames << ',' << mode << ','
                      << 100*used/std::chrono::duration<double>(restart-start).count() << ','
                      << us << ',' << (us > frames*1.e6/rate) << ',' << deferred << ',' << resumed << '\n';
        };
        measureIdle("quiet",0);
        measureIdle("panel",1);
        measureIdle("audition",2);
        return;
    }
    std::vector<double> times;
    times.reserve(std::size_t(iterations));
    const double budget = 1.e6 * frames / rate;
    int late = 0;
    const auto cpu = cpuSeconds();
    for (int i = 0; i < iterations; ++i) {
        const int phase = i % std::max(2, rate / frames);
        const auto start = Clock::now();
        render(false, phase == 0 && i ? 1 : phase == std::max(2, rate / frames) - 1 ? -1 : 0);
        times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        late += times.back() > budget;
        if (editor != "closed")
            juce::Timer::callPendingTimersSynchronously();
    }
    const double seconds = cpuSeconds() - cpu;
    const double rss = residentMiB();
    std::sort(times.begin(), times.end());
    unsigned deferred = 0;
    for (auto& p : processors)
        deferred += p->diagnostics.deferredBlocks.load();
    std::cout << "BENCH," << instances << ',' << rate << ',' << frames << ',' << parts << ',' << channels
              << ',' << editor << ',' << iterations << ',' << seconds * rate * 100 / (double(frames) * iterations)
              << ',' << (rss < 0 || initial < 0 ? -1 : rss - initial) << ',' << times[times.size()/2]
              << ',' << times[(times.size()-1)*99/100] << ',' << times.back() << ',' << late << ',' << deferred << '\n';
}
} // namespace performance
