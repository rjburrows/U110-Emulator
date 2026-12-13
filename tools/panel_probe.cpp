#include "machine.h"
#include "rom_catalog.h"
#include <iostream>
#include <streambuf>
namespace {struct Sink:std::streambuf {int_type overflow(int_type c) override{return traits_type::not_eof(c);}};}
int main(int argc,char**argv){try {
    if(argc<2 || argc>130)throw std::runtime_error("Usage: u110_panel_probe ROM_FOLDER [part|edit|left|right|dec|inc ...]");
    auto im=u110::loadRoms(argv[1],u110::catalog());std::vector<u110::Bytes> w;for(unsigned i=1;i<5;++i)w.push_back(std::move(im[i].bytes));auto raw=u110::assembleWaves(w);
    Sink sink;std::ostream log(&sink);u110::ProbeOptions opt;opt.modelPlayback=true;opt.playbackFrameRate=32000;opt.traceLimit=0;
    u110::Machine m(im[0].bytes,opt,log,&raw);if(!m.advanceTo(72000000))throw std::runtime_error(m.state().device);
    const auto show=[&](const char* action){auto p=m.panelFrame();std::cout<<"{\"action\":"<<u110::jsonString(action)<<",\"row0\":"<<u110::jsonString(p.lcd.row(0))<<",\"row1\":"<<u110::jsonString(p.lcd.row(1))<<",\"part_led\":"<<(p.leds.partOn()?"true":"false")<<",\"edit_led\":"<<(p.leds.editOn()?"true":"false")<<"}\n";};show("boot");
    for(int i=2;i<argc;++i){const std::string s=argv[i];unsigned b=6;
        if(s=="part")b=0;if(s=="edit")b=1;if(s=="left")b=2;if(s=="right")b=3;if(s=="dec")b=4;if(s=="inc")b=5;
        if(b==6)throw std::runtime_error("Unknown panel button");m.setPanelMask(std::uint8_t(1u<<b));
        if(!m.advanceTo(m.state().cycles+1200000))throw std::runtime_error(m.state().device);m.setPanelMask(0);
        if(!m.advanceTo(m.state().cycles+1200000))throw std::runtime_error(m.state().device);show(argv[i]);}
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
