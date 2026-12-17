#include "fixture_path.h"
#include "LoaderSession.h"
#include "rom_catalog.h"
#include <fstream>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace {
unsigned checks = 0;
void check(bool ok, const char* why) {
    ++checks;
    if (!ok)
        throw std::runtime_error(why);
}
LoaderView wait(LoaderSession& session) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    while (std::chrono::steady_clock::now() < end) {
        auto view = session.view();
        if (!view.busy)
            return view;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    throw std::runtime_error("Worker timeout");
}
} // namespace
int main(int argc, char** argv) {
    try {
        WorkerWake signal;
        signal.signal();
        signal.signal();
        const auto start = std::chrono::steady_clock::now();
        signal.wait(2000);
        check(std::chrono::steady_clock::now() - start < std::chrono::seconds(1),
              "Worker retains a notification sent before wait");
        LoaderSession a, b;
        check(!a.requestBoot(true) && !a.requestBoot(false), "Unloaded sessions refuse explicit boots");
        std::array<std::array<float, 19>, 6> dry{};
        std::array<float*, 6> dryPointers{};
        for (unsigned c = 0; c < 6; ++c) {
            dry[c].fill(1);
            dryPointers[c] = dry[c].data() + 1;
        }
        float silentLeft[17], silentRight[17];
        bool dryValid = true;
        a.renderAudio(silentLeft, silentRight, 17, 48000, .75f, dryPointers.data(), &dryValid);
        check(!dryValid, "Unloaded loader reports dry outputs unavailable");
        for (const auto& channel : dry)
            check(channel.front() == 1 && channel.back() == 1 &&
                      std::all_of(channel.begin() + 1, channel.end() - 1,
                                  [](float value) { return value == 0; }),
                  "Unloaded loader clears exactly the requested dry buffer span");
        check(!a.view().loaded && !a.view().busy && a.view().referenceDirectory.empty(),
              "Fresh instance has no implicit ROM directory");
        check(!a.request("relative") && !a.request(std::string(4097, 'x')), "Folder bounds validated");
        check(a.request(fixturePath("this-u110-rom-folder-does-not-exist")), "Load queued");
        check(wait(a).message.find("does not exist") != std::string::npos && !a.view().loaded,
              "Worker reports missing ROM directory");
        check(b.view().completed == 0, "Instances isolated");
        for (unsigned i = 0; i < 100; ++i)
            a.request(fixturePath("missing-u110-") + std::to_string(i));
        a.request("");
        check(wait(a).referenceDirectory.empty() && !a.view().loaded,
              "Coalesced requests cannot publish stale results");
        if (argc == 2) {
            {
                const auto fixture =
                    std::filesystem::temp_directory_path() /
                    ("u110-rom-cache-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
                std::filesystem::create_directory(fixture);
                struct Cleanup {
                    std::filesystem::path directory;
                    ~Cleanup() {
                        std::error_code ignored;
                        std::filesystem::remove_all(directory, ignored);
                    }
                } cleanup{fixture};
                const auto specs = u110::catalog();
                const auto images = u110::loadRoms(argv[1], specs);
                for (const auto& image : images)
                    std::filesystem::copy_file(image.path, fixture / image.spec.filename);
                LoaderSession cached, reader;
                cached.request(fixture.string());
                check(wait(cached).loaded, "Fixture populates the ROM discovery cache");
                reader.request(fixture.string());
                check(wait(reader).loaded, "Second instance loads the same verified ROM directory");
                const auto firmware = fixture / specs.front().filename;
                const auto modified = std::filesystem::last_write_time(firmware);
                auto bytes = images.front().bytes;
                bytes[0] ^= 0xff;
                std::ofstream file(firmware, std::ios::binary | std::ios::trunc);
                file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
                file.close();
                check(bool(file), "Same-size firmware mutation written");
                std::filesystem::last_write_time(firmware, modified);
                reader.request(fixture.string());
                const auto invalidated = wait(reader);
                check(invalidated.loaded && invalidated.failure == LoaderFailure::RomLoad &&
                          invalidated.message.find("SHA-256 mismatch") != std::string::npos,
                      "ROM cache invalidates on file change and retains the working engine");
            }
            a.request(argv[1]);
            b.request(argv[1]);
            auto one = wait(a), two = wait(b);
            check(one.loaded && two.loaded && one.boot && one.boot->reason == "cycle_budget" &&
                      one.boot->cardSense.reads == 140 && one.boot->muteBitReads == 141 &&
                      one.boot->outputControl.writes == 27 && one.boot->lcd.row(0) == "P-01:Ac.Piano   ",
                  "Native ROM worker load");
            check(one.boot != two.boot && one.boot->cpuRegistersSha256 == two.boot->cpuRegistersSha256,
                  "Independent native sessions");
            b.beginAudioBlock();
            const std::uint8_t cc[] = {0xb0, 7, 100};
            for (int i = 0; i < 3000; ++i)
                b.midiAudio(cc, 3);
            b.renderAudio(silentLeft, silentRight, 17, 48000, .75f);
            LoaderSession::FaultDetails fault;
            check(b.audioFault() != 0 && b.readFault(fault) && fault.code == b.audioFault() &&
                      fault.pc != 0 && !fault.reason[0],
                  "Queue exhaustion publishes CPU context without a spurious cycle-budget error");
            a.beginAudioBlock();
            a.panelButton(5, false);
            a.beginAudioBlock();
            float left[256], right[256];
            for (unsigned i = 0; i < 40; ++i)
                a.renderAudio(left, right, 256, 48000, .75f);
            a.publishNativeState();
            NativeState edited;
            check(a.nativeState(edited) && edited.panel.lcd.row(0).find("P-02:") == 0,
                  "Firmware edits the active patch before boot tests");
            check(a.requestBoot(false), "Warm boot queued");
            check(a.audioGeneration() == 0, "Boot mutes old engine until handoff");
            one = wait(a);
            check(one.loaded && one.boot->lcd.row(0).find("P-02:") == 0,
                  "Warm boot retains latest native patch selection");
            a.beginAudioBlock();
            check(a.audioGeneration() == one.memoryGeneration,
                  "Ready generation unmutes only the new engine");
            check(a.requestBoot(true), "Cold boot queued");
            one = wait(a);
            check(one.loaded && one.boot->lcd.row(0).find("P-01:") == 0,
                  "Cold boot restores factory patch despite stale edited mailbox");
            a.beginAudioBlock();
            a.request(fixturePath("this-u110-rom-folder-does-not-exist"));
            auto failed = wait(a);
            check(failed.loaded && failed.boot == one.boot &&
                      failed.referenceDirectory == one.activeDirectory,
                  "Failure preserves prior validated session");
            std::atomic<bool> running{true}, healthy{true};
            std::thread audio([&] {
                float left[128]{}, right[128]{};
                const std::uint8_t on[] = {0x90, 60, 100}, off[] = {0x80, 60, 0};
                while (running.load()) {
                    a.beginAudioBlock();
                    a.midiAudio(on, 3);
                    a.renderAudio(left, right, 128, 48000, 0.75f);
                    a.midiAudio(off, 3);
                    for (float value : left)
                        if (!std::isfinite(value) || std::abs(value) > 1)
                            healthy.store(false);
                }
            });
            struct Join {
                std::atomic<bool>& run;
                std::thread& thread;
                ~Join() {
                    run.store(false);
                    thread.join();
                }
            } join{running, audio};
            for (unsigned i = 0; i < 8; ++i) {
                const bool unload = i % 3 == 0;
                a.request(unload ? "" : argv[1]);
                auto changed = wait(a);
                check(changed.loaded != unload,
                      "Concurrent reload/unload completes without stale publication");
                if (!unload)
                    check(changed.boot && changed.boot->playback.frameRate == 32000,
                          "Every default reload prepares native U-110 playback");
            }
            check(healthy.load(),
                  "Concurrent engine handoff and worker reclamation preserve finite bounded audio");
        }
        {
            LoaderSession closing;
            closing.request(argc == 2 ? argv[1] : fixturePath("missing-u110"));
        }
        check(true, "Destruction joins pending/in-flight worker safely");
        std::cout << "PASS: " << checks << " loader worker checks"
                  << (argc == 2 ? " including private ROMs" : "; no Roland ROMs required") << '\n';
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
