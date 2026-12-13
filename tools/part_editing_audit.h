#pragma once
#include "native_engine.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <ostream>

namespace u110::acceptance {
inline void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class PartAudit {
public:
    NativeEngine engine;
    unsigned part=1;
    explicit PartAudit(std::shared_ptr<const NativeRoms> roms,const BatteryImage* memory=nullptr):engine(std::move(roms),memory){}
    float render(unsigned ms,std::vector<float>* capture=nullptr){float left[256],right[256],peak=0;for(unsigned remaining=ms*48;remaining;){
        const auto n=std::min(remaining,256u);engine.render(left,right,n,48000,.75f);remaining-=n;
        for(unsigned i=0;i<n;++i){require(std::isfinite(left[i]) && left[i]==right[i] && std::abs(left[i])<=1,"Part editing audio must remain finite bounded dry mix");peak=std::max(peak,std::abs(left[i]));}
        if(capture)capture->insert(capture->end(),left,left+n);
    }require(!engine.fault(),"Part editing operation faulted native renderer");return peak;}
    void midi(unsigned status,unsigned key,unsigned value){const std::uint8_t data[]={std::uint8_t(status),std::uint8_t(key),std::uint8_t(value)};require(engine.midi(data,3)==u110::MidiAction::none,"Part MIDI unexpectedly requested global reset");}
    void select(unsigned program){const std::uint8_t data[]={0xcf,std::uint8_t(program)};engine.midi(data,2);render(200);}
    void tap(unsigned bit){engine.panelInput(0,std::uint8_t(1u<<bit));render(200);}
    void taps(unsigned bit,unsigned count){for(unsigned i=0;i<count;++i)tap(bit);}
    void adjust(int count){taps(count<0?4:5,unsigned(std::abs(count)));}
    void row(const std::string& expected){for(unsigned i=0;i<25;++i){if(engine.panelFrame().lcd.row(1).find(expected)!=std::string::npos)return;render(40);}throw std::runtime_error("Firmware parameter did not display expected value: "+expected+"; got "+engine.panelFrame().lcd.row(1));}
    void enterPart(unsigned category){tap(1);taps(2,2);tap(3);tap(5);taps(2,2);tap(3);tap(5);taps(2,3);taps(3,category);tap(5);require(engine.panelFrame().leds.editOn(),"Native Edit LED must remain on in part parameter pages");}
    void choosePart(unsigned next){tap(0);require(engine.panelFrame().leds.partOn(),"Part selection must light the firmware Part LED");taps(next<part?2:3,next<part?part-next:next-part);part=next;tap(0);require(!engine.panelFrame().leds.partOn(),"Part selection toggle must release its firmware LED");require(engine.panelFrame().lcd.row(0).find("PART"+std::to_string(part))!=std::string::npos,"Cursor must select the requested native part");}
    void play(){for(unsigned i=0;i<8;++i){const auto title=engine.panelFrame().lcd.row(0);if(title.find("P-")==0 || title.find("TEMP:")==0){require(!engine.panelFrame().leds.editOn(),"Leaving editing must turn off Edit LED");return;}tap(1);}throw std::runtime_error("Cannot exit part editing");}
    std::uint32_t mask(){return engine.snapshot().playback.enabledMask;}
    unsigned release(){unsigned ms=0;while(mask() && ms<60000){render(100);ms+=100;}require(!mask(),"Part voices failed to release");return ms;}
    struct Hit {float peak;std::uint32_t mask;std::uint64_t starts;};
    Hit hit(unsigned channel,unsigned key=60){const auto before=engine.snapshot().playback.starts;midi(0x90|(channel-1),key,100);const float peak=render(180);const auto state=engine.snapshot();midi(0x80|(channel-1),key,0);release();return {peak,state.playback.enabledMask,state.playback.starts-before};}
    void range(unsigned low,unsigned high){taps(3,6);row("KEY RANGE LO");adjust(int(low));tap(3);row("KEY RANGE HI");adjust(int(high)-127);}
    void writeCurrent(){tap(1);taps(2,2);tap(3);tap(5);taps(2,2);taps(3,2);tap(5);tap(5);tap(4);row("OFF");tap(1);tap(3);tap(5);tap(5);row("Write Complete");play();}
};
struct PartEditingFixture {BatteryImage split;unsigned scenarios=0;};
inline double measuredPitch(PartAudit& a,double expected){
    std::vector<float> audio;audio.reserve(31200);a.midi(0x90,60,100);a.render(650,&audio);a.midi(0x80,60,0);a.release();
    std::vector<double> window;for(unsigned i=4800;i<28800;i+=4)window.push_back(audio[i]*(.5-.5*std::cos(2*3.141592653589793*(i-4800)/24000.)));
    double best=0,hz=0;for(unsigned step=0;step<=600;++step){const double candidate=expected*(.85+step*.0005),coefficient=2*std::cos(2*3.141592653589793*candidate/12000.);double previous=0,older=0;
        for(auto sample:window){const auto next=sample+coefficient*previous-older;older=previous;previous=next;}const auto energy=previous*previous+older*older-coefficient*previous*older;if(energy>best){best=energy;hz=candidate;}}
    require(best>1,"Part pitch must have a measurable audio fundamental");return hz;
}
inline PartEditingFixture runPartEditingAudit(const std::shared_ptr<const NativeRoms>& roms,std::ostream& log){
    PartEditingFixture result;
    {
        PartAudit a(roms);a.enterPart(0);a.taps(3,3);a.row("MIDI RCV. CH");a.adjust(2);a.row("MIDI RCV. CH=  3");a.play();
        const auto old=a.hit(1),changed=a.hit(3);require(old.peak==0 && !old.mask && changed.peak>.01f && changed.mask,"Custom receive channel must replace the old channel");
        const auto memory=a.engine.batteryImage();PartAudit copy(roms,&memory);require(copy.hit(1).peak==0 && copy.hit(3).peak>.01f,"Custom receive channel must survive temporary-patch cold restore");
        log<<"{\"case\":\"custom channel and temporary restore\",\"old_peak\":"<<old.peak<<",\"new_peak\":"<<changed.peak<<"}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);a.enterPart(0);a.range(60,72);a.play();
        for(unsigned key:{59u,60u,72u,73u}){const auto hit=a.hit(1,key);const bool inside=key>=60 && key<=72;require(inside?(hit.mask && hit.peak>.001f):(!hit.mask && hit.peak==0),"Custom key range boundaries must include endpoints and reject outside notes");}
        log<<"{\"case\":\"custom range boundaries\",\"keys\":[59,60,72,73],\"pass\":true}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);a.select(4);const auto layered=a.hit(1);require(layered.mask && layered.peak>.01f,"Same-channel layer must sound");
        a.enterPart(0);a.choosePart(2);a.taps(3,2);a.adjust(5);a.row("OFF");a.play();const auto single=a.hit(1);
        require(single.mask && single.starts>0 && layered.starts==single.starts*2,"Disabling one layered part must remove exactly its voice starts");
        log<<"{\"case\":\"layer and disabled part\",\"layer_starts\":"<<layered.starts<<",\"single_starts\":"<<single.starts<<"}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);a.select(4);a.enterPart(0);a.range(0,59);a.choosePart(2); // Same parameter field, different part.
        a.tap(2);a.row("KEY RANGE LO");a.adjust(60);a.play();
        const auto low=a.hit(1,59),high=a.hit(1,60);require(low.mask && high.mask && !(low.mask&high.mask) && low.starts==high.starts,"Custom split must route adjacent boundary keys into separate firmware voice groups");
        result.split=a.engine.batteryImage();PartAudit copy(roms,&result.split);const auto restoredLow=copy.hit(1,59),restoredHigh=copy.hit(1,60);
        require(restoredLow.starts==low.starts && restoredHigh.starts==high.starts && !(restoredLow.mask&restoredHigh.mask),"Custom split must survive temporary cold restore");
        log<<"{\"case\":\"custom split and restore\",\"low_mask\":"<<low.mask<<",\"high_mask\":"<<high.mask<<"}\n";++result.scenarios;
        a.writeCurrent();const auto written=a.engine.batteryImage();PartAudit stored(roms,&written);stored.select(4);
        const auto writtenLow=stored.hit(1,59),writtenHigh=stored.hit(1,60);
        require(stored.engine.panelFrame().lcd.row(0).find("P-05:")==0 && writtenLow.starts==low.starts && writtenHigh.starts==high.starts && !(writtenLow.mask&writtenHigh.mask),"Written split must recall from stored patch after cold boot");
        log<<"{\"case\":\"written split cold recall\",\"patch\":5,\"pass\":true}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);const auto before=a.hit(1);a.enterPart(0);a.tap(3);a.adjust(53);a.row("CHOIR 1");a.play();const auto tone=a.hit(1);
        require(before.mask && tone.mask && before.starts==2 && tone.starts==1,"Changing a detuned piano to a single choir must change native partial allocation");
        a.enterPart(1);a.adjust(-100);a.play();const auto quiet=a.hit(1);require(quiet.peak<tone.peak*.5f,"Native part level edit must attenuate the tone");
        log<<"{\"case\":\"tone and part level\",\"old_starts\":"<<before.starts<<",\"new_starts\":"<<tone.starts<<",\"full_peak\":"<<tone.peak<<",\"quiet_peak\":"<<quiet.peak<<"}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);a.enterPart(0);for(unsigned part=2;part<=6;++part)a.choosePart(part);
        a.taps(3,2);a.adjust(-6);a.tap(3);a.adjust(3);a.row("MIDI RCV. CH=  9");a.play();
        require(a.hit(9).peak>.01f && a.hit(1).peak>.01f && a.hit(6).peak==0,"All six parts must be selectable; custom part six can be activated without rerouting part one");
        log<<"{\"case\":\"select all six and activate part six\",\"channel\":9,\"pass\":true}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);
        const auto original=measuredPitch(a,261.625565);a.enterPart(2);a.row("SHIFT CRS.");a.adjust(-12);a.row("-12");a.play();const auto octave=measuredPitch(a,130.812783);
        require(std::abs(original/261.625565-1)<.005 && std::abs(octave/original-.5)<.005,"Native coarse tuning minus 12 must lower actual audio one octave");
        log<<"{\"case\":\"part coarse pitch\",\"original_hz\":"<<original<<",\"octave_hz\":"<<octave<<"}\n";++result.scenarios;
    }
    {
        PartAudit a(roms);a.midi(0x90,60,100);const auto fast=a.render(40);a.midi(0x80,60,0);const auto shortTail=a.release();
        a.enterPart(1);a.taps(3,2);a.row("ENV ATTACK");a.adjust(-5);a.row("- 5");a.play();a.midi(0x90,60,100);const auto slow=a.render(40);a.midi(0x80,60,0);a.release();
        require(slow<fast*.75f,"Native attack edit must slow onset at the same observation time");
        a.enterPart(1);a.taps(2,8);a.taps(3,2);a.adjust(5);a.tap(3);a.row("ENV RELEASE");a.adjust(-5);a.row("- 5");a.play();
        a.midi(0x90,60,100);a.render(40);a.midi(0x80,60,0);const auto longTail=a.release();require(longTail>shortTail,"Native release edit must lengthen the actual firmware envelope");
        log<<"{\"case\":\"part attack and release\",\"fast_peak\":"<<fast<<",\"slow_peak\":"<<slow<<",\"short_ms\":"<<shortTail<<",\"long_ms\":"<<longTail<<"}\n";++result.scenarios;
    }
    // This is firmware allocation inside existing groups, not a host allocator.
    for(unsigned repeated=0;repeated<2;++repeated){PartAudit a(roms);std::uint64_t starts=0;for(unsigned i=0;i<100;++i){a.midi(0x90,repeated?60:24+i%80,100);a.render(15);const auto state=a.engine.snapshot();require(!(state.playback.enabledMask&1),"Voice zero must remain reserved during stealing");starts=state.playback.starts;}
        require(starts>=100,"Voice starts must continue after the initial allocation fills");for(unsigned i=0;i<100;++i){a.midi(0x80,repeated?60:24+i%80,0);a.render(3);}const auto tail=a.release();require(a.render(100)==0,"Overlapping/stolen voices must reach exact silence after balanced releases");
        log<<"{\"case\":\"voice stealing and balanced release\",\"repeated_key\":"<<(repeated?"true":"false")<<",\"starts\":"<<starts<<",\"release_ms\":"<<tail<<"}\n";++result.scenarios;
    }
    for(unsigned repeated=0;repeated<2;++repeated){PartAudit a(roms);a.select(59);a.midi(0x92,60,100);a.render(100);const auto other=a.mask();require(other!=0,"Isolation reference part must be sounding");
        for(unsigned i=0;i<100;++i){a.midi(0x90,repeated?60:12+i,100);a.render(15);}
        a.midi(0xb0,123,0);unsigned elapsed=0;while(a.mask()!=other && elapsed<60000){a.render(100);elapsed+=100;require((a.mask()&other)==other,"Overload All Notes Off cut the unrelated part");}
        require(a.mask()==other,"All Notes Off after 100 overlapping notes must preserve the unrelated part without global restart");
        a.midi(0x82,60,0);a.release();require(a.render(100)==0,"Remaining part note-off must reach exact silence");
        log<<"{\"case\":\"overload All Notes Off isolation\",\"notes\":100,\"repeated_key\":"<<(repeated?"true":"false")<<",\"pass\":true}\n";++result.scenarios;
    }
    log<<"{\"part_editing\":\"PASS\",\"scenarios\":"<<result.scenarios<<"}\n";return result;
}
}
