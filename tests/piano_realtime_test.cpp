#include "piano_engine.h"
#include <cstdlib>
#include <iostream>
#include <new>
namespace {thread_local bool tracking=false;thread_local unsigned allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete[](void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
int main(){
 auto b=std::make_shared<u110::PianoBank>();b->decodedWaves.resize(0x400000);
 for(auto& key:b->keys){key[0].count=1;key[0].partials[0].parameters={0,0,0,0,0,0x40,0,0xd0,0,0,0,0,1,0,0,0};}
 u110::PianoEngine piano(b);float left[128]{},right[128]{};tracking=true;
 for(unsigned i=0;i<1000;++i){std::uint8_t on[]={0x90,std::uint8_t(21+i%88),100},off[]={0x80,on[1],0},pedal[]={0xb0,64,std::uint8_t(i&1?127:0)},bend[]={0xe0,std::uint8_t(i%128),64};piano.midi(on,3);piano.render(left,right,128,48000);piano.midi(off,3);piano.midi(pedal,3);piano.midi(bend,3);if(i%29==0)piano.audition(true);if(i%31==0)piano.audition(false);if(i%71==0)piano.reset();}
 tracking=false;
 if(allocations){std::cerr<<"FAIL: DSP allocated "<<allocations<<" C++ heap blocks\n";return 1;}
 std::cout<<"PASS: zero C++ heap allocations during 1000 MIDI/render/controller/reset cycles\n";
}
