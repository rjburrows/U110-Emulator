#include "dry_output_routing.h"
#include <iostream>
#include <stdexcept>
int main(){try{
    unsigned checks=0;const auto check=[&](bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);};
    u110::PcmInit pcm;pcm.configurationKnown=7;pcm.configuration={0,0x21,0x60};u110::OutputControl output;output.knownRoutes=255;output.controlKnown=true;output.control=1;output.routes={16,32,1,1,2,2,4,8};
    std::array<std::int32_t,32> voices{};for(unsigned i=1;i<32;++i)voices[i]=65536;
    u110::DryOutputRouting::Frame frame;check(u110::DryOutputRouting::render(voices,pcm,output,frame),"Mode 20 dry grouping supported");check(frame==u110::DryOutputRouting::Frame{7,8,4,4,4,4},"Mode 20 matches documented 31-voice partition and all six physical destinations");
    voices.fill(0);voices[28]=65536;check(u110::DryOutputRouting::render(voices,pcm,output,frame) && frame==u110::DryOutputRouting::Frame{0,0,0,0,0,1},"Upper voice pool reaches output six without leakage");
    pcm.configuration[2]=0x20;output.routes={0,2,0,0,0,1,0,0};voices.fill(65536);voices[0]=0;check(u110::DryOutputRouting::render(voices,pcm,output,frame) && frame==u110::DryOutputRouting::Frame{15,16,0,0,0,0},"Mode 8 matches documented 15/16 partition");
    pcm.configuration[2]=0;output.routes={0,3,0,0,0,0,0,0};check(u110::DryOutputRouting::render(voices,pcm,output,frame) && frame==u110::DryOutputRouting::Frame{31,31,0,0,0,0},"Mode 22 duplicates its shared mono group to outputs one and two");
    pcm.configuration[2]=0x1e;frame.fill(1);check(!u110::DryOutputRouting::render(voices,pcm,output,frame) && frame==u110::DryOutputRouting::Frame{},"Unresolved effect configurations are explicitly unavailable, never guessed");
    pcm.configuration[2]=0;output.knownRoutes=127;check(!u110::DryOutputRouting::render(voices,pcm,output,frame),"Unwritten routes do not become zero-filled hardware facts");output.knownRoutes=255;pcm.configuration[1]=32;check(!u110::DryOutputRouting::render(voices,pcm,output,frame),"Unestablished LP configuration is refused");
    std::cout<<"PASS: "<<checks<<" dry output routing checks; no ROMs required\n";
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
