#include "LiveMidiTransfer.h"
#include "sysex_live.h"
#include <chrono>
namespace {
using Clock=std::chrono::steady_clock;
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void digit(u110::Bytes& b,unsigned value){b.push_back((value>>14)&127);b.push_back((value>>7)&127);b.push_back(value&127);}
}

LiveMidiTransfer::LiveMidiTransfer(LoaderSession& s,MidiActivity& a,std::shared_ptr<MidiTransferBackend> b):session(s),activity(a),backend(b?std::move(b):makeCoreMidiBackend()),worker([this]{run();}){}
LiveMidiTransfer::~LiveMidiTransfer(){stopping.store(true);cancel();wake.notify_all();worker.join();}
void LiveMidiTransfer::cancel()noexcept{cancelled.store(true);receiving.store(false);wake.notify_all();}
LiveMidiView LiveMidiTransfer::view()const{std::lock_guard<std::mutex> lock(mutex);return state;}
void LiveMidiTransfer::update(float progress,const std::string& message){std::lock_guard<std::mutex> lock(mutex);state.progress=progress;state.message=message;}
bool LiveMidiTransfer::start(const LiveMidiJob& next){std::lock_guard<std::mutex> lock(mutex);if(state.busy)return false;
    if(!session.view().loaded || session.view().busy || next.device>15 || ((next.action==LiveMidiAction::Send || next.action==LiveMidiAction::Request) && next.output.isEmpty()) || (next.action!=LiveMidiAction::Send && next.input.isEmpty())){state.message="Load the ROMs and select the required MIDI ports/device channel.";return false;}
    job=next;cancelled.store(false);state={true,0,"Starting MIDI transfer..."};pending=true;wake.notify_one();return true;
}
void LiveMidiTransfer::handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage& m){if(!receiving.load(std::memory_order_acquire))return;activity.observe(m.getRawData(),std::size_t(m.getRawDataSize()));if(!m.isSysEx())return;if(!incoming.push(m.getRawData(),unsigned(m.getRawDataSize())))receiveError.store(true,std::memory_order_release);}
void LiveMidiTransfer::handlePartialSysexMessage(juce::MidiInput*,const juce::uint8* data,int bytes,double){if(receiving.load() && bytes>0){activity.observe(data,std::size_t(bytes));if(bytes>266)receiveError.store(true);}}
void LiveMidiTransfer::run(){for(;;){LiveMidiJob next;{std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[&]{return pending || stopping.load();});if(stopping.load())return;next=job;pending=false;}
    try { perform(next); }
    catch(const std::exception& e) { update(0,e.what()); }
    catch(...) { update(0,"Unexpected MIDI transfer failure."); }
    receiving.store(false);std::lock_guard<std::mutex> lock(mutex);state.busy=false;
}}
void LiveMidiTransfer::perform(const LiveMidiJob& request){
    auto ticket=session.view().generation;
    const auto check=[&]{if(stopping.load() || cancelled.load()){session.cancelSysexTransfer(ticket);throw std::runtime_error("MIDI transfer cancelled; completed writes are not undone.");}if(session.view().generation!=ticket)throw std::runtime_error("MIDI transfer stopped because the emulator session changed.");};
    const auto pause=[&](Clock::time_point end){while(Clock::now()<end){check();std::unique_lock<std::mutex> lock(mutex);wake.wait_for(lock,std::chrono::milliseconds(5),[&]{return cancelled.load() || stopping.load();});}};
    const auto await=[&](std::uint64_t id){const auto end=Clock::now()+std::chrono::seconds(120);for(;;){check();auto v=session.view();if(!v.busy){require(v.generation==id,"MIDI candidate was superseded");return v;}if(Clock::now()>=end){session.cancelSysexTransfer(id);throw std::runtime_error("MIDI candidate preparation timed out; pending application cancelled");}pause(Clock::now()+std::chrono::milliseconds(10));}};
    check();
    std::unique_ptr<MidiOutputConnection> output;
    if(request.action!=LiveMidiAction::Receive){require(backend->available(request.output,false),"Selected MIDI output is disconnected");output=backend->openOutput(request.output);require(bool(output),"Cannot open selected MIDI output");}
    if(request.action==LiveMidiAction::Send){
        update(0,"Preparing firmware dump for MIDI send...");ticket=session.requestSysexDump(request.bank);require(ticket!=0,"The emulator is busy; retry MIDI send");auto v=await(ticket);require(v.exportGeneration==ticket && bool(v.exportData),v.message.c_str());auto packets=u110::parsePatchFile(*v.exportData).packets;
        for(std::size_t i=0;i<packets.size();++i){check();require(backend->available(request.output,false),"MIDI output disconnected during transfer");packets[i].device=std::uint8_t(request.device);auto bytes=u110::encodeSysex({packets[i]});output->send(juce::MidiMessage(bytes.data(),int(bytes.size())));update(float(i+1)/float(packets.size()),"Sending MIDI dump: "+std::to_string(i+1)+" / "+std::to_string(packets.size())+" packets");pause(Clock::now()+std::chrono::microseconds(u110::midiPacketIntervalUs(bytes.size())));}
        update(1,"MIDI dump sent. Check the receiving U-110 to confirm it loaded.");return;
    }
    incoming.reset();receiveError.store(false);require(backend->available(request.input,true),"Selected MIDI input is disconnected");auto input=backend->openInput(request.input,this);require(bool(input),"Cannot open selected MIDI input");
    struct StopInput{std::atomic<bool>& armed;std::unique_ptr<MidiInputConnection>& input;~StopInput(){armed.store(false);input->stop();input.reset();}}cleanup{receiving,input};
    receiving.store(true);input->start();
    if(request.action==LiveMidiAction::Request){check();u110::Bytes bytes{0xf0,0x41,std::uint8_t(request.device),0x23,0x11};digit(bytes,request.bank?u110::sysexBank:u110::sysexTemporary);digit(bytes,request.bank?0x4000:256);unsigned sum=0;for(std::size_t i=5;i<bytes.size();++i)sum+=bytes[i];bytes.push_back((-sum)&127);bytes.push_back(0xf7);output->send(juce::MidiMessage(bytes.data(),int(bytes.size())));}
    update(0,request.action==LiveMidiAction::Request?"Dump requested; waiting for the U-110...":"Receive armed. Start the selected bulk dump on the U-110.");
    u110::LiveSysexReceive receiver(request.bank,std::uint8_t(request.device));auto last=Clock::now(),started=last,portCheck=last;bool gotData=false;
    while(!receiver.complete()){check();require(!receiveError.load(),"MIDI receive overflow or oversized message; active bank retained");auto now=Clock::now();require(now-started<std::chrono::seconds(120) && now-last<std::chrono::seconds(gotData?10:60),"MIDI receive timed out; incomplete dump discarded");
        if(now-portCheck>std::chrono::milliseconds(500)){require(backend->available(request.input,true),"MIDI input disconnected; incomplete dump discarded");portCheck=now;}
        u110::Bytes bytes;while(incoming.pop(bytes)){if(bytes.size()<5 || bytes[1]!=0x41 || bytes[3]!=0x23)continue;if(receiver.add(bytes)){gotData=true;last=Clock::now();update(receiver.progress(),"Receiving MIDI dump...");}else update(receiver.progress(),"Ignored another U-110 device channel; check the channel selection.");if(receiver.complete())break;}
        if(!receiver.complete())pause(Clock::now()+std::chrono::milliseconds(5));
    }
    receiving.store(false);input->stop();require(!receiveError.load(),"MIDI receive overflow or oversized message; active bank retained");check();update(1,"Verifying received dump through firmware...");ticket=session.requestSysexBytes(receiver.file());require(ticket!=0,"The emulator became busy; received dump was not applied");auto v=await(ticket);require(v.message.find("Imported")==0,v.message.c_str());update(1,"MIDI dump received and verified. "+v.message);
}
