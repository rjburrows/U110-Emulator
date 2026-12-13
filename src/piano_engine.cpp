#include "piano_engine.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace u110 {
namespace {
std::shared_ptr<const PianoBank> checked(std::shared_ptr<const PianoBank> bank) {
    if(!bank || bank->decodedWaves.size()!=0x400000) throw std::invalid_argument("Piano needs a complete ROM bank");
    for(const auto& key:bank->keys) if(key[0].count>2) throw std::invalid_argument("Piano partial count");
    return bank;
}
}
PianoEngine::PianoEngine(std::shared_ptr<const PianoBank> b):bank(checked(std::move(b))),lp(bank->decodedWaves) {reset();}
void PianoEngine::reset() {lp.reset();notes={};channels={};previous={};current={};baseSteps={};mask=0;serial=0;phase=0;}
void PianoEngine::enableMask() {for(unsigned g=0;g<4;++g) lp.write(std::uint8_t(0x11+g*2),std::uint8_t(mask>>(g*8)));}
float PianoEngine::envelope(const Note& n) {
    if(n.releasing) return n.releaseLevel*float(std::max(0.0,1.0-n.releaseAge/0.12));
    return float(std::min(1.0,n.age/0.002)*(0.18+0.82*std::exp(-n.age/2.5)));
}
void PianoEngine::release(Note& n) {if(n.active && !n.releasing) {n.releaseLevel=envelope(n);n.releaseAge=0;n.releasing=true;n.pending=false;}}
void PianoEngine::start(unsigned channel,unsigned key,unsigned velocity) {
    const auto& plan=bank->keys[key][0];if(!plan.count)return;
    unsigned slot=0;bool free=false;
    for(unsigned i=0;i<notes.size();++i) if(!notes[i].active) {slot=i;free=true;break;}
    if(!free) for(unsigned i=1;i<notes.size();++i) if(notes[i].serial<notes[slot].serial) slot=i;
    auto& n=notes[slot];const auto tail=n.active?n.last:0.f;
    mask&=~(3u<<(slot*2));enableMask();
    n={};n.active=true;n.held=true;n.key=key;n.channel=channel;n.count=plan.count;n.serial=++serial;n.tail=tail;
    for(unsigned partial=0;partial<plan.count;++partial) {
        const unsigned voice=slot*2+partial;const auto& p=plan.partials[partial].parameters;
        const double velocityGain=double(velocity)/100.;
        const double volume=lpLib::LP::envelopeLevel(p[7])*velocityGain*velocityGain;
        const auto level=std::uint32_t(std::clamp(volume,0.,67108863.));
        lp.write(0x1f,std::uint8_t(voice));
        for(unsigned word=0;word<8;++word) {
            unsigned value=p[word*2]|(unsigned(p[word*2+1])<<8);
            if(word==0) value=level&65535;
            if(word==1) value=(value&0xfc00)|((level>>16)&1023);
            if(word==3) value=0; // hold LP volume; the explicit MVP envelope owns release
            lp.write(std::uint8_t(word*2+1),std::uint8_t(value>>8));lp.write(std::uint8_t(word*2),std::uint8_t(value));
        }
        baseSteps[voice]=p[4]|(unsigned(p[5])<<8);previous[voice]=current[voice]=0;
        mask|=1u<<voice;
    }
    pitch(channel);enableMask();
}
void PianoEngine::pitch(unsigned channel) {
    const auto ratio=std::pow(2.,double(channels[channel].bend)/8192.*2./12.);
    for(unsigned i=0;i<16;++i) if(notes[i].active && notes[i].channel==channel) for(unsigned p=0;p<notes[i].count;++p) {
        const unsigned v=i*2+p,step=unsigned(std::clamp(std::lround(baseSteps[v]*ratio),1l,65535l));
        lp.write(0x1f,std::uint8_t(v));lp.write(5,std::uint8_t(step>>8));lp.write(4,std::uint8_t(step));
    }
}
void PianoEngine::audition(bool on) {
    // A private controller lane keeps the GUI test note independent of all
    // sixteen MIDI channels, including a host note on channel 16 / middle C.
    for(auto& n:notes) if(n.active && n.channel==16) {n.held=false;release(n);}
    if(on) start(16,60,100);
}
void PianoEngine::midi(const std::uint8_t* data,std::size_t size) {
    if(!data || size!=3 || data[1]>127 || data[2]>127) return;
    const unsigned channel=data[0]&15,key=data[1],value=data[2],kind=data[0]&0xf0;
    if(kind==0x90 && value) {start(channel,key,value);return;}
    if(kind==0x80 || (kind==0x90 && !value)) {
        // Match the oldest still-held instance, so repeated same-key note-ons
        // receive one note-off each rather than stopping every overlapping note.
        Note* match=nullptr;for(auto& n:notes) if(n.active && n.held && n.channel==channel && n.key==key && (!match || n.serial<match->serial)) match=&n;
        if(match) {match->held=false;if(channels[channel].sustain) match->pending=true;else release(*match);}return;
    }
    if(kind==0xe0) {channels[channel].bend=int(key|(value<<7))-8192;pitch(channel);return;}
    if(kind!=0xb0) return;
    auto& c=channels[channel];
    if(key==7) c.volume=float(value)/127;
    if(key==11) c.expression=float(value)/127;
    if(key==64) {c.sustain=value>=64;if(!c.sustain) for(auto& n:notes) if(n.channel==channel && n.pending) release(n);}
    if(key==123) for(auto& n:notes) if(n.active && n.channel==channel) {n.held=false;if(c.sustain) n.pending=true;else release(n);}
    if(key==120) {for(unsigned i=0;i<16;++i) if(notes[i].channel==channel) {notes[i]={};mask&=~(3u<<(i*2));previous[i*2]=previous[i*2+1]=current[i*2]=current[i*2+1]=0;}enableMask();}
    if(key==121) {c={};pitch(channel);for(auto& n:notes) if(n.channel==channel && n.pending) release(n);}
}
unsigned PianoEngine::activeNotes() const {unsigned count=0;for(const auto& n:notes) count+=n.active;return count;}
void PianoEngine::render(float* left,float* right,std::size_t count,double rate,float gain) {
    if(!left || !right) return;
    if(!std::isfinite(rate) || rate<8000 || rate>384000) {std::fill_n(left,count,0);std::fill_n(right,count,0);return;}
    gain=std::isfinite(gain)?std::clamp(gain,0.f,1.f):0.f;
    const double dt=1./rate;
    for(std::size_t sample=0;sample<count;++sample) {
        phase+=32000./rate;
        while(phase>=1) {phase-=1;previous=current;auto values=lp.renderSample();for(unsigned v=0;v<32;++v)current[v]=float(values[v])/65536.f;}
        float sum=0;
        for(unsigned i=0;i<16;++i) {
            auto& n=notes[i];if(!n.active)continue;
            n.age+=dt;if(n.releasing)n.releaseAge+=dt;
            const float env=envelope(n);float value=0;
            for(unsigned p=0;p<n.count;++p) {const auto v=i*2+p;value+=previous[v]+(current[v]-previous[v])*float(phase);}
            value=value*env*channels[n.channel].volume*channels[n.channel].expression+n.tail*float(std::max(0.,1.-n.age/0.005));
            n.last=value;sum+=value;
            if(n.releasing && n.releaseAge>=0.12) {mask&=~(3u<<(i*2));n={};previous[i*2]=previous[i*2+1]=current[i*2]=current[i*2+1]=0;enableMask();}
        }
        gainNow+=(gain-gainNow)*float(std::min(1.,dt/0.005));
        left[sample]=right[sample]=std::tanh(sum*gainNow);
    }
}
}
