#include "native_engine.h"
#include "rom_catalog.h"
#include "NativeStateMailbox.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <thread>
namespace {
unsigned checks = 0;
void check(bool v, const char* why) {
    ++checks;
    if (!v)
        throw std::runtime_error(why);
}
void render(u110::NativeEngine& e, unsigned n) {
    float l[256], r[256];
    while (n) {
        auto count = std::min(n, 256u);
        e.render(l, r, count, 48000, .75f);
        n -= count;
    }
    check(!e.fault(), "Panel/patch operation keeps native renderer healthy");
}
void tap(u110::NativeEngine& e, unsigned button) {
    e.panelInput(0, std::uint8_t(1u << button));
    render(e, 9600);
}
} // namespace
int main(int argc, char** argv) {
    try {
        NativeStateMailbox<NativeState> box;
        NativeState read;
        check(!box.read(read), "Empty native mailbox has no snapshot");
        std::atomic<bool> done{false}, healthy{true};
        const auto reader = [&] {
            NativeState state;
            while (!done.load()) {
                if (!box.read(state))
                    continue;
                const auto v = std::uint8_t(state.generation);
                if (!std::all_of(state.memory.backup.begin(), state.memory.backup.end(),
                                 [&](auto b) { return b == v; }) ||
                    !std::all_of(state.memory.external.begin(), state.memory.external.end(),
                                 [&](auto b) { return b == std::uint8_t(v ^ 255); }))
                    healthy.store(false);
            }
        };
        std::thread one(reader), two(reader);
        NativeState value;
        for (unsigned i = 1; i <= 2000; ++i) {
            value.generation = i;
            value.memory.backup.fill(std::uint8_t(i));
            value.memory.external.fill(std::uint8_t(i ^ 255));
            if (i % 2)
                box.publish(value);
            else
                box.publishWith([&](NativeState& slot) noexcept {
                    slot.generation = i;
                    slot.memory.backup = value.memory.backup;
                    slot.memory.external = value.memory.external;
                });
        }
        done.store(true);
        one.join();
        two.join();
        box.publish(value);
        check(healthy.load() && box.read(read) && read.generation == 2000,
              "Multiple readers see consistent fixed native RAM/display snapshots");
        u110::Bytes rom(65536, 0xfd);
        const std::uint8_t code[] = {0xb3, 1, 0, 0x13, 0x20, 0xc7, 1, 0x10, 0x21, 0x20, 0x27, 0xf4};
        std::copy(std::begin(code), std::end(code), rom.begin() + 0x2080);
        u110::BatteryImage seed;
        seed.backup[0x111] = 0x5a;
        seed.external[0x100] = 0x7c;
        std::ostringstream log;
        u110::ProbeOptions options;
        options.traceLimit = 0;
        u110::Machine machine(rom, options, log, nullptr, &seed);
        check(machine.setPanelMask(32) && !machine.setPanelMask(64),
              "Only six valid physical switch bits are accepted");
        check(machine.advanceTo(10000) && machine.state().memory.backup[0x110] == 0xdf,
              "Live CPU reads pressed panel switch levels");
        machine.setPanelMask(0);
        machine.advanceTo(20000);
        check(machine.state().memory.backup[0x110] == 255, "Live CPU observes panel release");
        check(machine.batteryImage().backup[0x111] == 0x5a && machine.batteryImage().external[0x100] == 0x7c,
              "Cold memory image preserves both physical SRAM chips");
        {
            u110::Bytes program(65536, 0xfd), waves(0x400000, 0);
            const u110::Bytes stores = {0xa1, 0xfd, 0xff, 0x20, 0xc3, 1, 0, 0x12, 0x20, 0xc3,
                                        1,    0,    0x21, 0x20, 0xb3, 1, 0, 0x10, 0x22};
            std::copy(stores.begin(), stores.end(), program.begin() + 0x2080);
            std::ostringstream trace;
            u110::ProbeOptions native;
            native.modelPlayback = true;
            native.playbackFrameRate = 32000;
            native.traceLimit = 0;
            u110::Machine ledWord(program, native, trace, &waves);
            ledWord.advanceTo(5000);
            const auto state = ledWord.snapshot();
            check(state.leds.writes == 1 && state.leds.editOn() && !state.leds.partOn(),
                  "Native word write drives LED D0/D1 once; upper data lane cannot overwrite latch");
            check(state.memory.backup[0x100] == 0xfd && state.memory.backup[0x101] == 0xff,
                  "Native wide bus preserves both lanes for SRAM");
            native.modelPlayback = false;
            u110::Machine historical(program, native, trace, &waves);
            historical.advanceTo(5000);
            check(historical.state().leds.writes == 2 && !historical.state().leds.editOn(),
                  "Historical byte-decomposed LED checkpoint remains explicit");
        }
        if (argc == 2) {
            auto im = u110::loadRoms(argv[1], u110::catalog());
            auto r = std::make_shared<u110::NativeRoms>();
            r->firmware = std::make_shared<const u110::Bytes>(std::move(im[0].bytes));
            std::vector<u110::Bytes> w;
            for (unsigned i = 1; i < 5; ++i)
                w.push_back(std::move(im[i].bytes));
            r->waves = std::make_shared<const u110::Bytes>(u110::assembleWaves(w));
            u110::NativeEngine e(r);
            tap(e, 5);
            check(e.panelFrame().lcd.row(0).find("P-02:") == 0, "Inc recalls the next real factory patch");
            tap(e, 4);
            check(e.panelFrame().lcd.row(0).find("P-01:") == 0, "Dec recalls the previous patch");
            tap(e, 1);
            check(e.panelFrame().lcd.row(0).find("Select Mode") == 0 && e.panelFrame().leds.editOn(),
                  "Edit enters the original firmware menu and lights its real LED");
            tap(e, 3);
            tap(e, 5);
            tap(e, 5);
            tap(e, 5);
            check(e.panelFrame().lcd.row(0).find("PATCH:COM:NAME") == 0,
                  "Cursor and Enter navigate native patch editing");
            tap(e, 5);
            check(e.panelFrame().lcd.row(1).find("NAME=Bc.Piano") == 0, "Inc edits a real native patch name");
            {
                const auto unwritten = e.batteryImage();
                u110::NativeEngine copy(r, &unwritten);
                check(copy.panelFrame().lcd.row(0).find("TEMP:Bc.Piano") == 0,
                      "Unsaved native edits survive as a temporary patch after restore");
            }
            tap(e, 1);
            tap(e, 1);
            tap(e, 3);
            tap(e, 3);
            tap(e, 5);
            tap(e, 5);
            tap(e, 4); // Memory protection OFF.
            check(e.panelFrame().lcd.row(1).find("OFF") != std::string::npos,
                  "Native memory protection can be disabled");
            tap(e, 1);
            tap(e, 3);
            tap(e, 5); // Write page.
            std::cout << "WRITE PAGE " << e.panelFrame().lcd.row(0) << " / " << e.panelFrame().lcd.row(1)
                      << '\n';
            tap(e, 5);
            std::cout << "AFTER WRITE " << e.panelFrame().lcd.row(0) << " / " << e.panelFrame().lcd.row(1)
                      << '\n';
            for (unsigned i = 0; i < 8 && e.panelFrame().lcd.row(0).find("P-") != 0; ++i)
                tap(e, 1);
            const auto memory = e.batteryImage();
            u110::NativeEngine restored(r, &memory);
            std::cout << "RAM RESTORE " << restored.panelFrame().lcd.row(0) << '\n';
            check(restored.panelFrame().lcd.row(0).find("Bc.Piano") != std::string::npos,
                  "Written user patch survives a native battery-image cold restore");
            u110::NativeEngine partMachine(r);
            tap(partMachine, 1);
            tap(partMachine, 3);
            tap(partMachine, 5);
            tap(partMachine, 3);
            tap(partMachine, 5);
            tap(partMachine, 0);
            tap(partMachine, 5);
            tap(partMachine, 0);
            tap(partMachine, 5);
            check(!partMachine.fault() && partMachine.snapshot().midiTransmitted > 0,
                  "Part-button MIDI transmission completes into disconnected MIDI Out without muting native "
                  "audio");
        }
        std::cout << "PASS: " << checks << " native panel/mailbox checks\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
