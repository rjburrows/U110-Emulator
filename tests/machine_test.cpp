#include "machine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok) throw std::runtime_error(message);}
u110::Bytes program(std::initializer_list<std::uint8_t> code) {
    u110::Bytes rom(65536,0xfd);std::copy(code.begin(),code.end(),rom.begin()+0x2080);return rom;
}
}
int main(int argc,char** argv) {
    try {
        u110::CardSense cards;
        check(cards.externalLevels()==0xff,"Absent cards read high after ground-biased HC04 inverters");
        constexpr unsigned pins[]={0,2,1,3};
        for (unsigned slot=0;slot<4;++slot) {cards.presentSlots=1u<<slot;check(cards.externalLevels()==(0xff^(1u<<pins[slot])),"Physical slot order follows SENS 1,3,2,4 connector wiring");}
        for (unsigned slots=0;slots<16;++slots) {cards.presentSlots=slots;check((cards.externalLevels()&0xf0)==0xf0,"Card sense never changes mute or NC upper inputs");}
        auto rom=program({0xb0,0x0f,0x20,0xc7,1,0,0x21,0x20,0x27,0xf6});
        const auto original=rom;
        u110::ProbeOptions opt;opt.traceLimit=1000;
        std::ostringstream a,b,c;
        u110::Machine whole(rom,opt,a),sliced(rom,opt,b);
        check(whole.advanceTo(12000),"Empty-slot Port 1 reads allow continuous execution");
        for (unsigned t=1;t<=12000;t+=37) check(sliced.advanceTo(t),"Arbitrary slices preserve instruction overshoot");
        sliced.advanceTo(12000);
        check(a.str()==b.str() && whole.snapshot().cpuRegistersSha256==sliced.snapshot().cpuRegistersSha256 && whole.state().memory.backup==sliced.state().memory.backup,"Sliced and unsliced CPU/device histories match");
        check(whole.state().memory.backup[0x100] == 0xff && whole.state().cardSense.reads > 1 &&
                  rom == original,
              "Native firmware reads documented empty-slot level without a ROM patch");
        {
            auto fast = opt;
            fast.traceLimit = 0;
            std::ostringstream quiet;
            u110::Machine untraced(rom, fast, quiet);
            check(untraced.advanceTo(12000) && untraced.state().instructions == whole.state().instructions &&
                      untraced.snapshot().cpuRegistersSha256 == whole.snapshot().cpuRegistersSha256 &&
                      untraced.state().traceEvents == 0,
                  "Trace-free fetch preserves CPU execution");
            check(!untraced.advanceTo(24000, untraced.state().instructions) &&
                      untraced.state().reason == "instruction_budget",
                  "Trace-free execution retains instruction guard");
            fast.modelCardSense = false;
            fast.modelPlayback = true;
            auto disabled = program({0x27, 0xfe});
            u110::Machine noPlayback(disabled, fast, quiet);
            check(noPlayback.advanceTo(12000) && !noPlayback.state().modelPlayback &&
                      noPlayback.state().playback.frames == 0,
                  "Disabled playback has no scheduled sample deadline");
        }
        opt.modelCardSense = false;
        auto old = u110::probe(rom, opt, c);
        check(old.device=="port1_unresolved_input" && old.pc==0x2080,"Historical full-byte refusal is preserved");
        rom=program({0xb1,9,0x11,0xb1,5,0x0e,0xb1,0x80,0x0e,0xb0,7,0x20,0xc7,1,0,0x21,0x20,0x27,0xf6});opt.modelCardSense=true;
        std::ostringstream uartLog;u110::Machine uart(rom,opt,uartLog);
        const std::uint8_t bytes[]={0x90,60,100};
        check(uart.enqueueMidi(0,bytes,3),"Bounded queue accepts a three-byte message");
        uart.advanceTo(3830);check(!uart.state().midiBytes,"Byte cannot arrive before its ten MIDI wire bits");
        uart.advanceTo(4000);check(uart.state().midiBytes==1 && uart.state().memory.backup[0x100]==0x90,"CPU receives status byte through SBUF");
        uart.advanceTo(8000);check(uart.state().midiBytes==2 && uart.state().memory.backup[0x100]==60,"Data byte retains 3840-tick wire spacing");
        uart.advanceTo(12000);check(uart.state().midiBytes==3 && uart.state().memory.backup[0x100]==100 && !uart.state().midiOverruns,"Polled bytes reach CPU unchanged without overrun");
        check(!uart.enqueueMidi(0,bytes,3) && !uart.enqueueMidi(13000,nullptr,1),"Reject past timestamps and invalid buffers");
        std::uint8_t large[8192]{};
        check(uart.enqueueMidi(13000,large,8192) && !uart.enqueueMidi(13000,bytes,1),"Queue saturation rejects the whole next message");
        auto idle=program({0xb1,9,0x11,0xb1,5,0x0e,0xb1,0x80,0x0e,0x27,0xfe});std::ostringstream stalledLog;u110::Machine stalled(idle,opt,stalledLog);
        stalled.enqueueMidi(0,bytes,3);stalled.advanceTo(12000);
        check(stalled.state().midiOverruns==2,"A busy CPU incurs real UART overrun instead of slowing the MIDI cable");
        auto disabledRom=program({0x27,0xfe});std::ostringstream disabledLog;u110::Machine disabled(disabledRom,opt,disabledLog);
        disabled.enqueueMidi(0,bytes,3);disabled.advanceTo(12000);
        check(!disabled.state().midiBytes && disabled.state().midiDisabledDrops==3,"Disabled hardware receiver drops cable bytes instead of queuing them for later");
        check(!uart.enqueueMidi(UINT64_MAX,bytes,3),"Timestamp overflow rejects the entire message");
        auto incomplete=program({0x04,0x20,0x22,0x27,0xfe});std::ostringstream incompleteLog;
        auto stopped=u110::probe(incomplete,opt,incompleteLog);
        check(stopped.reason=="cpu_no_progress","Incomplete imported instruction returns through the no-progress guard instead of hanging");
        auto txRom=program({0xb1,9,0x11,0xb1,5,0x0e,0xb1,0x80,0x0e,0xb1,0x55,7,0x27,0xfe});
        std::ostringstream txStrictLog;u110::Machine txStrict(txRom,opt,txStrictLog);
        check(!txStrict.advanceTo(20000) && txStrict.state().device=="uart","Historical diagnostic refuses UART transmission");
        auto txOptions=opt;txOptions.modelPlayback=true;u110::Bytes txWaves(0x400000);std::ostringstream txLog;u110::Machine tx(txRom,txOptions,txLog,&txWaves);
        check(tx.advanceTo(3000) && !tx.state().midiTransmitted,"Known U-110 UART waits for the ten-bit MIDI frame");
        check(tx.advanceTo(20000) && tx.state().midiTransmitted==1,"Disconnected MIDI Out accepts exactly one timed completion");
        std::uint8_t capturedByte=0;check(!tx.takeMidiOut(capturedByte),"Normal playback does not capture MIDI Out bytes");
        auto captureOptions=txOptions;captureOptions.captureMidiOut=true;std::ostringstream captureLog;u110::Machine capture(txRom,captureOptions,captureLog,&txWaves);
        check(capture.advanceTo(20000) && capture.takeMidiOut(capturedByte) && capturedByte==0x55 && !capture.takeMidiOut(capturedByte),"Offline capture records exactly the completed UART byte");
        check(capture.snapshot().cpuRegistersSha256==tx.snapshot().cpuRegistersSha256,"Offline capture does not change native CPU completion behavior");
        std::ostringstream badTxLog;auto badTxRom=program({0xb1,0x55,7,0x27,0xfe});u110::Machine badTx(badTxRom,txOptions,badTxLog,&txWaves);
        check(!badTx.advanceTo(20000) && badTx.state().device=="uart_transmitter_profile","Native MIDI Out still rejects unmodeled UART configuration");
        if (argc==2) {
            auto images=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes> inputs;
            for (std::size_t i=1;i<images.size();++i) inputs.push_back(std::move(images[i].bytes));
            auto mapped=u110::assembleWaves(inputs);u110::ProbeOptions native;native.traceLimit=0;
            std::ostringstream firstLog,slicedLog;
            u110::Machine first(images[0].bytes,native,firstLog,&mapped),split(images[0].bytes,native,slicedLog,&mapped);
            check(first.advanceTo(72000000),"Native one-shot startup reaches idle");
            for (std::uint64_t t=12345;t<72000000;t+=12345) check(split.advanceTo(t),"Native sliced startup retains the CPU/device machine");
            check(split.advanceTo(72000000),"Native sliced startup reaches the same deadline");
            const auto summary=[](const u110::Machine& machine){std::ostringstream out;u110::writeResult(out,machine.snapshot());return out.str();};
            check(summary(first)==summary(split),"Native CPU/RAM/PCM/LCD/card/counter snapshots match across startup slice boundaries");
            check(first.enqueueMidi(first.state().cycles,bytes,3) && split.enqueueMidi(split.state().cycles,bytes,3),"Native UART messages enqueue after either startup history");
            check(!first.advanceTo(84000000),"Conservative native MIDI reaches a strict voice activation boundary");
            for (std::uint64_t t=72001000;t<84000000;t+=1000) if (!split.advanceTo(t)) break;
            check(summary(first)==summary(split) && first.state().device=="pcm_voice_activation" && first.state().midiBytes==3 && !first.state().midiOverruns,"Native MIDI, LCD IRQs and PCM state are invariant across irregular execution slices");
        }
        std::cout << "PASS: " << checks << " card-sense, persistent machine and UART checks\n";
    }catch(const std::exception& e){std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
