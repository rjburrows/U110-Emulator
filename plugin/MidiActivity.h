#pragma once
#include "lcd.h"
#include <atomic>
#include <cstddef>

// Multiple MIDI producers, UI readers. Observational only: no clock, queue,
// allocations or firmware writes in MIDI/audio callbacks.
class MidiActivity {
    static_assert(std::atomic<unsigned>::is_always_lock_free,"Activity counters must be lock-free");
public:
    struct Snapshot {unsigned all=0;std::array<unsigned,16> channels{};};
    void flashGlobal() noexcept {all.fetch_add(1,std::memory_order_relaxed);}
    void observe(const std::uint8_t* bytes,std::size_t size) noexcept {
        if(!bytes || !size || bytes[0]<0x80)return;
        flashGlobal();
        const auto status=bytes[0];
        if(status>=0xf0)return;
        const std::size_t required=(status&0xe0)==0xc0?2:3;
        if(size!=required || bytes[1]>127 || (required==3 && bytes[2]>127))return;
        channels[status&15].fetch_add(1,std::memory_order_relaxed);
    }
    Snapshot snapshot() const noexcept {
        Snapshot s;s.all=all.load(std::memory_order_relaxed);
        for(unsigned i=0;i<16;++i)s.channels[i]=channels[i].load(std::memory_order_relaxed);
        return s;
    }
private:
    std::atomic<unsigned> all{0};
    std::array<std::atomic<unsigned>,16> channels{};
};

// UI-thread state; injected monotonic milliseconds keep timing deterministic in
// tests and independent of host transport, audio rate and device suspension.
class MidiActivityDisplay {
public:
    struct Lights {bool all=false;std::array<bool,16> channels{};};
    explicit MidiActivityDisplay(MidiActivity::Snapshot initial={}):previous(initial) {}
    Lights poll(const MidiActivity::Snapshot& next,double now) noexcept {
        if(next.all!=previous.all)allUntil=now+120.;
        for(unsigned i=0;i<16;++i)if(next.channels[i]!=previous.channels[i])until[i]=now+120.;
        previous=next;Lights lights;lights.all=allUntil>now;
        for(unsigned i=0;i<16;++i)lights.channels[i]=until[i]>now;
        return lights;
    }
private:
    MidiActivity::Snapshot previous;
    double allUntil=0;std::array<double,16> until{};
};

// Normal firmware patch LCD: six receive-channel slots. The tens digit for
// channels 10–16 shares the separator cell (CGRAM 3); CGRAM 7 is the plain bar.
// Do not guess assignments from part indexes or modify emulated LCD RAM.
inline std::string midiActivityRow(const u110::Lcd& lcd,const MidiActivityDisplay::Lights& lights) {
    auto row=lcd.row(1);const auto title=lcd.row(0);
    const bool patch=(title.compare(0,5,"TEMP:")==0) ||
        (title.compare(0,2,"P-")==0 && title[2]>='0' && title[2]<='9' && title[3]>='0' && title[3]<='9' && title[4]==':');
    if(!patch || row.compare(0,4,"MIDI")!=0)return row;
    for(unsigned slot=0;slot<6;++slot){
        const unsigned prefix=4+slot*2,col=prefix+1;
        const auto separator=static_cast<unsigned char>(row[prefix]);
        if((separator!=7 && separator!=3) || row[col]<'0' || row[col]>'9')continue;
        const unsigned channel=unsigned(row[col]-'0')+(separator==3?10u:0u);
        if(channel<1 || channel>16 || !lights.channels[channel-1])continue;
        row[prefix]=7;row[col]='*';
    }
    return row;
}
