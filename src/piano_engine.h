#pragma once
#include "piano_bank.h"
#include "lp/lp.h"
namespace u110 {
// MVP ROM piano. Firmware-derived maps, software envelopes; not live board emulation.
// Construct/destroy off the audio callback. All MIDI/render operations are bounded.
class PianoEngine {
public:
    explicit PianoEngine(std::shared_ptr<const PianoBank>);
    void reset();
    void audition(bool on);
    void midi(const std::uint8_t*,std::size_t);
    void render(float* left,float* right,std::size_t count,double sampleRate,float gain=0.75f);
    unsigned activeNotes() const;
private:
    struct Note {bool active=false,held=false,pending=false;unsigned key=0,channel=0,count=0;std::uint64_t serial=0;double age=0,releaseAge=0;float releaseLevel=0,last=0,tail=0;bool releasing=false;};
    struct Channel {bool sustain=false;float volume=1,expression=1;int bend=0;};
    std::shared_ptr<const PianoBank> bank;
    lpLib::LP lp;
    std::array<Note,16> notes{};
    std::array<Channel,17> channels{};
    std::array<float,32> previous{},current{};
    std::array<unsigned,32> baseSteps{};
    std::uint32_t mask=0;
    std::uint64_t serial=0;
    double phase=0;
    float gainNow=0.75f;
    void enableMask();
    void start(unsigned channel,unsigned key,unsigned velocity);
    void release(Note&);
    void pitch(unsigned channel);
    static float envelope(const Note&);
};
}
