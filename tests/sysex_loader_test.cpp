#include "fixture_path.h"
#include "LoaderSession.h"
#include "sysex.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#include <cmath>
namespace {
unsigned checks=0;
void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
LoaderView wait(LoaderSession& s){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(std::chrono::steady_clock::now()<end){auto v=s.view();if(!v.busy)return v;std::this_thread::sleep_for(std::chrono::milliseconds(2));}throw std::runtime_error("SysEx worker timeout");}
u110::Bytes read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
void write(const std::filesystem::path& p,const u110::Bytes& b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());check(bool(f),"Temporary SysEx fixture written");}
}
int main(int argc,char**argv){try{
    LoaderSession session;check(!session.requestSysexFile("relative.syx",SysexFileAction::Import),"Relative SysEx path refused");check(!session.requestSysexFile(fixturePath("tmp/u110.txt"),SysexFileAction::Import),"Wrong file extension refused");check(!session.requestSysexFile(fixturePath("tmp/u110.syx"),SysexFileAction::ExportPatch),"Unloaded export refused");
    if(argc==2){session.request(argv[1]);auto original=wait(session);check(original.loaded,"Native ROMs prepared for SysEx worker tests");
        const auto folder=std::filesystem::temp_directory_path()/std::filesystem::path("u110-sysex-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directory(folder);struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}}cleanup{folder};
        std::atomic<bool> running{true},healthy{true};std::atomic<unsigned> blocks{0};std::thread audio([&]{float l[128],r[128];const std::uint8_t on[]={0x90,60,100};bool first=true;while(running.load()){session.beginAudioBlock();if(first){session.midiAudio(on,3);first=false;}session.renderAudio(l,r,128,48000,.75f);session.publishNativeState();for(float v:l)if(!std::isfinite(v)||std::abs(v)>1)healthy.store(false);++blocks;}});struct Join{std::atomic<bool>& run;std::thread& thread;~Join(){run.store(false);thread.join();}}join{running,audio};
        auto output=folder/"current.syx";const auto before=blocks.load();check(session.requestSysexFile(output.string(),SysexFileAction::ExportPatch),"Current patch export queued");auto exported=wait(session);check(exported.boot==original.boot && exported.memoryGeneration==original.memoryGeneration && blocks.load()>before,"Export keeps active engine and audio callbacks running");auto bytes=read(output);auto file=u110::parsePatchFile(bytes);check(file.temporary && file.patches==1,"Export is a complete native temporary patch file");
        check(session.requestSysexFile(output.string(),SysexFileAction::ExportPatch),"Existing destination check queued");check(wait(session).message.find("new .syx filename")!=std::string::npos && read(output)==bytes,"Export never overwrites an existing file");
        const auto longName=folder/(std::string(512,'x')+".syx");
        check(session.requestSysexFile(longName.string(),SysexFileAction::ExportPatch),"Invalid destination name reaches export commit");
        check(wait(session).message.find("Cannot commit SysEx export:")!=std::string::npos,
              "Commit errors other than existing files report their filesystem failure");
        const auto resetCount=session.view().completed;const auto panicExport=folder/"panic.syx";check(session.requestSysexFile(panicExport.string(),SysexFileAction::ExportPatch),"Export queued alongside Panic");session.requestPanic();
        const auto resetDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(session.view().completed<resetCount+2 && std::chrono::steady_clock::now()<resetDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(session.view().completed>=resetCount+2 && wait(session).loaded && std::filesystem::exists(panicExport),"Panic is not lost while a file export is pending");
        file.packets[0].data[8]=2;for(auto& p:file.packets)p.device=3;const auto edited=folder/"edited.syx";write(edited,u110::encodeSysex(file.packets));check(session.requestSysexFile(edited.string(),SysexFileAction::Import),"Temporary patch import queued");auto imported=wait(session);check(imported.loaded && imported.boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"Successful import publishes cold-restored native temporary patch");
        auto invalid=bytes;invalid[136]^=1;const auto bad=folder/"bad.syx";write(bad,invalid);check(session.requestSysexFile(bad.string(),SysexFileAction::Import),"Invalid import checked on worker");auto rejected=wait(session);check(rejected.boot==imported.boot && rejected.message.find("checksum")!=std::string::npos,"Invalid import preserves the working bank and reports checksum failure");
        const auto failedResetCount=session.view().completed;check(session.requestSysexFile(bad.string(),SysexFileAction::Import),"Invalid import queued alongside Panic");session.requestPanic();
        const auto failedResetDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(session.view().completed<failedResetCount+2 && std::chrono::steady_clock::now()<failedResetDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(session.view().completed>=failedResetCount+2 && wait(session).loaded && session.view().boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"Panic survives a failed import and preserves the last good patch");
        const auto reloadResetCount=session.view().completed;check(session.request(fixturePath("missing-u110-sysex-reload-fixture")),"Invalid ROM reload queued alongside Panic");session.requestPanic();
        const auto reloadResetDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);while(session.view().completed<reloadResetCount+2 && std::chrono::steady_clock::now()<reloadResetDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(session.view().completed>=reloadResetCount+2 && wait(session).loaded && session.view().boot->lcd.row(0).find("TEMP:Bc.Piano")==0,"Panic survives a failed ROM reload without losing imported patch RAM");
        const auto dumpTicket=session.requestSysexDump(false);check(dumpTicket!=0,"MIDI transport can request a memory-only firmware dump");auto ready=wait(session);check(ready.exportGeneration==dumpTicket && ready.exportData && u110::parsePatchFile(*ready.exportData).temporary,"Memory-only dump is published with its request generation");
        const auto byteTicket=session.requestSysexBytes(invalid);check(byteTicket!=0,"Received bytes queued for candidate validation");check(wait(session).message.find("checksum")!=std::string::npos,"Invalid received bytes are rejected without a file");
        const auto retained=session.view().boot;const auto cancelledTicket=session.requestSysexDump(true);check(cancelledTicket!=0,"Cancellable bank preparation queued");session.cancelSysexTransfer(cancelledTicket);check(!session.view().busy && session.view().boot==retained,"Cancelling transport preparation preserves active engine");
        const auto cancelled=folder/"cancelled.syx";check(session.requestSysexFile(cancelled.string(),SysexFileAction::ExportBank),"Bank export queued before replacement");session.request("");check(!wait(session).loaded && !std::filesystem::exists(cancelled),"Superseded export cannot create a stale file");check(healthy.load(),"Concurrent SysEx file operations preserve finite bounded callback audio");
    }
    std::cout<<"PASS: "<<checks<<" SysEx loader checks"<<(argc==2?" including private ROMs":"; no Roland ROMs required")<<'\n';
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
