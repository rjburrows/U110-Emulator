#include "piano_engine.h"
#include "rom_catalog.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void message(u110::PianoEngine& e,unsigned status,unsigned a,unsigned b){std::uint8_t m[]={std::uint8_t(status),std::uint8_t(a),std::uint8_t(b)};e.midi(m,3);}
std::shared_ptr<u110::PianoBank> synthetic() {
 auto bank=std::make_shared<u110::PianoBank>();bank->decodedWaves.resize(0x400000,0);
 bank->decodedWaves[1]=0x70;bank->decodedWaves[2]=0x90;bank->decodedWaves[3]=0x70;bank->decodedWaves[4]=0x90;
 for(auto& key:bank->keys){auto& plan=key[0];plan.count=1;plan.partials[0].parameters={0,0,0,0,0,0x20,0,0xd0,0,0,0,0,1,0,0,0};}
 return bank;
}
float render(u110::PianoEngine& e,unsigned count=24000,double rate=48000) {
 std::vector<float> l(count),r(count);e.render(l.data(),r.data(),count,rate);float peak=0;
 for(unsigned i=0;i<count;++i){check(std::isfinite(l[i])&&l[i]==r[i]&&std::abs(l[i])<=1,"Finite bounded dual-mono output");peak=std::max(peak,std::abs(l[i]));}return peak;
}
}
int main(int argc,char** argv){try {
 bool refused=false;try {u110::buildPiano({},{});}catch(const std::invalid_argument&){refused=true;}check(refused,"Malformed wave map is refused before decoding");
 refused=false;try {u110::PianoEngine invalid(nullptr);}catch(const std::invalid_argument&){refused=true;}check(refused,"Missing piano bank refused");
 auto bank=synthetic();
 for(double rate:{44100.,48000.,96000.}){
  u110::PianoEngine e(bank);check(render(e,256,rate)==0,"Fresh piano is silent");
  message(e,0x90,60,100);check(render(e,2048,rate)>0.001,"Note-on produces nonzero ROM output");
  message(e,0x80,60,0);render(e,unsigned(rate*.15),rate);check(e.activeNotes()==0&&render(e,512,rate)==0,"Note-off reaches exact silence after the MVP release");
 }
 u110::PianoEngine e(bank);message(e,0x90,60,100);render(e,2000);message(e,0xb0,64,127);message(e,0x80,60,0);
 check(render(e)>0&&e.activeNotes()==1,"Pedal holds a released key");message(e,0xb0,64,0);render(e,8000);check(!e.activeNotes(),"Pedal-up completes release");
 message(e,0x90,60,100);message(e,0x90,60,90);message(e,0x90,60,0);render(e,8000);check(e.activeNotes()==1,"Velocity-zero note-off releases one repeated note");
 message(e,0xb0,123,0);render(e,8000);check(!e.activeNotes(),"All notes off releases held notes");
 for(unsigned k=30;k<70;++k)message(e,0x90,k,100);check(e.activeNotes()==16,"Voice stealing bounds polyphony at sixteen notes");check(render(e,2000)<=1,"Full polyphony is bounded");message(e,0xb0,120,0);check(!e.activeNotes()&&render(e,256)==0,"All sound off clears voices and resampler history");
 message(e,0x90,60,40);const auto soft=render(e,4000);e.reset();message(e,0x90,60,110);const auto loud=render(e,4000);check(loud>soft*2,"Velocity controls audible level");e.reset();check(render(e,256)==0,"Panic resets all sounding notes");
 e.reset();message(e,0x9f,60,100);e.audition(true);render(e,512);e.audition(false);render(e,8000);
 check(e.activeNotes()==1,"Audition release cannot stop a host middle C on MIDI channel sixteen");message(e,0x8f,60,0);render(e,8000);check(e.activeNotes()==0,"Host and audition note-offs both complete independently");
 u110::PianoEngine whole(bank),split(bank);message(whole,0x90,64,100);message(split,0x90,64,100);
 float a[1000],b[1000],c[1000],d[1000];whole.render(a,b,1000,48000);unsigned i=0;while(i<1000){unsigned n=std::min(1000-i,(i%113)+1);split.render(c+i,d+i,n,48000);i+=n;}check(std::equal(a,a+1000,c),"Different host block sizes produce identical samples");
 if(argc==2){auto images=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes>waves;for(unsigned i=1;i<5;++i)waves.push_back(images[i].bytes);auto raw=u110::assembleWaves(waves);auto built=u110::buildPiano(images[0].bytes,raw);std::shared_ptr<const u110::PianoBank> native=std::move(built.bank);
  for(unsigned key=21;key<=108;++key)check(native->keys[key][0].count>0,"Complete 88-key native piano map");
  u110::PianoEngine real(native);
  for(unsigned key:{60,69,72}) {
    real.reset();message(real,0x90,key,100);std::vector<float> left(48000),right(48000);real.render(left.data(),right.data(),left.size(),48000);
    const double expected=440.*std::pow(2.,(int(key)-69)/12.);double best=0,measured=0;
    for(unsigned step=0;step<=400;++step) {
      const double hz=expected*(0.9+0.2*step/400.),coefficient=2*std::cos(2*3.141592653589793*hz/12000.);double previous=0,older=0;
      for(unsigned i=4800;i<28800;i+=4) {const double window=0.5-0.5*std::cos(2*3.141592653589793*(i-4800)/24000.);const double next=left[i]*window+coefficient*previous-older;older=previous;previous=next;}
      const double energy=previous*previous+older*older-coefficient*previous*older;if(energy>best) {best=energy;measured=hz;}
    }
    check(best>1 && std::abs(measured/expected-1)<0.003,"Native piano musical tuning within 0.3 percent");
    std::cout<<"Pitch key "<<key<<": "<<measured<<" Hz (expected "<<expected<<")\n";
  }
  real.reset();message(real,0x90,60,100);check(render(real)>0.02,"Native ROM middle C is audible");message(real,0x80,60,0);render(real,8000);check(!real.activeNotes()&&render(real,1000)==0,"Native ROM piano reaches exact note-off silence");
 }
 std::cout<<"PASS: "<<checks<<" piano MVP checks"<<(argc==2?" including private ROMs":"; synthetic ROM data")<<'\n';
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
