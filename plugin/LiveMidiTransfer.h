#pragma once
#include "LoaderSession.h"
#include "MidiActivity.h"
#include "MidiBackend.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <atomic>
#include <cstring>
struct LiveMidiView {bool busy=false;float progress=0;std::string message="Choose MIDI ports; transfers start only when requested.";};
enum class LiveMidiAction {Send,Receive,Request};
struct LiveMidiJob {LiveMidiAction action=LiveMidiAction::Receive;bool bank=false;unsigned device=15;juce::String input,output;};
class MidiPacketQueue {
    static_assert(std::atomic<unsigned>::is_always_lock_free,"MIDI callback queue requires lock-free counters");
    struct Packet {std::array<std::uint8_t,266> bytes{};unsigned size=0;};
    std::array<Packet,128> slots;
    std::atomic<unsigned> read{0},write{0};
public:
    bool push(const std::uint8_t* bytes,unsigned size)noexcept{const auto w=write.load(std::memory_order_relaxed);if(!bytes || !size || size>266 || w-read.load(std::memory_order_acquire)==slots.size())return false;auto& p=slots[w%slots.size()];std::memcpy(p.bytes.data(),bytes,size);p.size=size;write.store(w+1,std::memory_order_release);return true;}
    bool pop(u110::Bytes& bytes){const auto r=read.load(std::memory_order_relaxed);if(r==write.load(std::memory_order_acquire))return false;const auto& p=slots[r%slots.size()];bytes.assign(p.bytes.begin(),p.bytes.begin()+p.size);read.store(r+1,std::memory_order_release);return true;}
    void reset()noexcept{read.store(0);write.store(0);} // producer must be stopped
};
class LiveMidiTransfer final : private juce::MidiInputCallback {
public:
    explicit LiveMidiTransfer(LoaderSession&,MidiActivity&,std::shared_ptr<MidiTransferBackend> backend={});
    ~LiveMidiTransfer()override;
    bool start(const LiveMidiJob&);
    void cancel()noexcept;
    LiveMidiView view()const;
private:
    void handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage&)override;
    void handlePartialSysexMessage(juce::MidiInput*,const juce::uint8*,int,double)override;
    void run();
    void perform(const LiveMidiJob&);
    void update(float,const std::string&);
    LoaderSession& session;
    MidiActivity& activity;
    std::shared_ptr<MidiTransferBackend> backend;
    MidiPacketQueue incoming;
    std::atomic<bool> receiving{false},receiveError{false},cancelled{false},stopping{false};
    mutable std::mutex mutex;std::condition_variable wake;LiveMidiView state;LiveMidiJob job;bool pending=false;
    std::thread worker;
};
