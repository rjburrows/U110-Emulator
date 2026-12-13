#include "rom_catalog.h"
#include "probe.h"
#include <fstream>
#include <cstdio>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
std::uint64_t number(const std::string& s,std::uint64_t max) {
    if (s.empty() || s.find_first_not_of("0123456789")!=std::string::npos) throw std::runtime_error("Expected a nonnegative decimal integer: " + s);
    std::size_t used=0;
    auto n=std::stoull(s,&used);
    if (used!=s.size() || n>max) throw std::runtime_error("Numeric option outside permitted range: " + s);
    return n;
}
}
int main(int argc,char** argv) {
    std::filesystem::path directory,tracePath;
    u110::ProbeOptions options;
    bool validateOnly=false;
    std::uint64_t historicalDefaultCycles=60000000;
    bool patchProfile=false;
    bool historicalProfile=false,batterySpecified=false,panelCheckpoint=false,cyclesSpecified=false;
    try {
        for (int i=1;i<argc;++i) {
            const std::string arg=argv[i];
            if (arg=="--help") {
                std::cout << "U-110 stage 1 boot-bus probe (bounded idle scan; no host audio; --stage0 retains stage 0)\n"
                             "Usage: u110_probe --rom-dir DIR [--validate-only] [--trace FILE]\n"
                             "       [--cycles N] [--instructions N] [--trace-limit N] [--stage0 | --stage1a | --stage1b | --stage1c | --stage1d | --stage1e | --stage1f | --stage1g | --stage1h | --stage1i | --stage1j]\n"
                             "       [--floating-p24-high] (diagnostic check of the unconnected input)\n"
                             "       [--mute-sense-low] (independent RMW diagnostic; wired bit tests keep board levels)\n"
                             "       [--lcd-no-completion-irq] (negative-control diagnostic)\n"
                             "       [--battery-mv N] (ideal powered-board input, 0..5000; default 3000)\n"
                             "Budgets: 1..120000000 cycles, 1..10000000 instructions, 0..1000000 trace events.\n"
                             "Exit: 0 validated, 1 input/I-O error, 2 arguments, 3 unmodeled hardware, 4 budget, 5 CPU fault.\n";
                return 0;
            }
            if (arg=="--validate-only") {validateOnly=true;continue;}
            if (arg=="--stage0" || arg=="--stage1a" || arg=="--stage1b" || arg=="--stage1c" || arg=="--stage1d" || arg=="--stage1e" || arg=="--stage1f" || arg=="--stage1g" || arg=="--stage1h" || arg=="--stage1i" || arg=="--stage1j") {
                if (historicalProfile) throw std::runtime_error("Choose only one historical profile");
                historicalProfile=true;
                if (arg=="--stage0") options.modelBootIo=false;
                else if (arg=="--stage1a") options.modelBanks=false;
                else if (arg=="--stage1b") options.modelPcmInit=false;
                else if (arg=="--stage1c") options.modelLcd=false;
                else if (arg=="--stage1d") options.modelAnalog=false;
                else if (arg=="--stage1e") {options.modelPanel=false;panelCheckpoint=true;}
                else if (arg=="--stage1f") {options.modelWaveRead=false;panelCheckpoint=true;}
                else if (arg=="--stage1g") {options.modelPort1=false;panelCheckpoint=true;}
                else if (arg=="--stage1h") {options.modelOutputControl=false;panelCheckpoint=true;}
                else if (arg=="--stage1i") {options.modelMuteInput=false;patchProfile=true;panelCheckpoint=true;historicalDefaultCycles=72000000;}
                else {options.modelCardSense=false;patchProfile=true;panelCheckpoint=true;historicalDefaultCycles=72000000;}
                continue;
            }
            if (arg=="--floating-p24-high") {options.floatingP24High=true;continue;}
            if (arg=="--mute-sense-low") {options.muteSenseLow=true;continue;}
            if (arg=="--lcd-no-completion-irq") {options.lcdCompletionIrq=false;continue;}
            if (arg!="--rom-dir" && arg!="--trace" && arg!="--cycles" && arg!="--instructions" && arg!="--trace-limit" && arg!="--battery-mv") throw std::runtime_error("Unknown option: " + arg);
            if (++i>=argc) throw std::runtime_error("Missing value for " + arg);
            const std::string value=argv[i];
            if (arg=="--rom-dir") directory=value;
            else if (arg=="--trace") tracePath=value;
            else if (arg=="--cycles") {options.cycles=number(value,120000000);cyclesSpecified=true;}
            else if (arg=="--instructions") options.instructions=number(value,10000000);
            else if (arg=="--trace-limit") options.traceLimit=number(value,1000000);
            else {options.batteryMv=number(value,5000);batterySpecified=true;}
        }
        if (historicalProfile && !cyclesSpecified) options.cycles=historicalDefaultCycles;
        if (directory.empty()) throw std::runtime_error("--rom-dir is required");
        if (!options.cycles || !options.instructions) throw std::runtime_error("Budgets must be positive");
        if (historicalProfile && !patchProfile && options.modelOutputControl && options.muteSenseLow) throw std::runtime_error("Mute-sense diagnostic requires the current profile");
        if (historicalProfile && !panelCheckpoint && options.floatingP24High) throw std::runtime_error("Floating-pin diagnostic requires the current banked profile");
        if (historicalProfile && !panelCheckpoint && !options.lcdCompletionIrq) throw std::runtime_error("LCD interrupt diagnostic requires the current profile");
        if (historicalProfile && !panelCheckpoint && batterySpecified) throw std::runtime_error("Battery diagnostic requires the current profile");
        if (validateOnly && !tracePath.empty()) throw std::runtime_error("--trace cannot be combined with --validate-only");
    } catch (const std::exception& e) {
        std::cerr << "Argument error: " << e.what() << '\n';return 2;
    }
    try {
        auto roms=u110::loadRoms(directory,u110::catalog());
        std::ostringstream capture;
        if (!tracePath.empty()) {
            if (std::filesystem::exists(tracePath)) throw std::runtime_error("Trace path already exists: " + tracePath.string());
        }
        std::ostream& out=tracePath.empty()?std::cout:capture;
        out << "{\"type\":\"rom_validation\",\"profile\":\"u110_203\",\"roms\":[";
        for (std::size_t i=0;i<roms.size();++i) {
            if (i) out << ',';
            out << "{\"id\":" << u110::jsonString(roms[i].spec.id) << ",\"size\":" << roms[i].bytes.size()
                << ",\"sha256\":" << u110::jsonString(roms[i].spec.sha256) << '}';
        }
        out << "]}\n";
        int status=0;
        if (!validateOnly) {
            std::vector<u110::Bytes> waves;
            for (std::size_t i=1;i<roms.size();++i) waves.push_back(std::move(roms[i].bytes));
            auto mapped=u110::assembleWaves(waves);
            if (mapped.size()!=0x400000) throw std::runtime_error("Invalid wave map");
            auto result=u110::probe(roms[0].bytes,options,out,&mapped);
            status=result.reason=="unmodeled_device"?3:
                   (result.reason=="cycle_budget" || result.reason=="instruction_budget"?4:5);
        }
        out.flush();
        if (!out) throw std::runtime_error("Output write failed");
        if (!tracePath.empty()) {
            // C11 exclusive-create mode: never truncate source material or another capture,
            // including if a file appears after the preflight existence check.
            auto* file=std::fopen(tracePath.string().c_str(),"wx");
            if (!file) throw std::runtime_error("Cannot exclusively create trace: " + tracePath.string());
            const auto text=capture.str();
            const bool written=std::fwrite(text.data(),1,text.size(),file)==text.size();
            const bool closed=std::fclose(file)==0;
            if (!written || !closed) throw std::runtime_error("Trace write/close failed");
        }
        return status;
    } catch (const std::exception& e) {
        std::cerr << "U-110: " << e.what() << '\n';return 1;
    }
}
