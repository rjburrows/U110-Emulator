#include "MidiActivity.h"
#include <iostream>
#include <thread>
#include <vector>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
u110::Lcd fixture(){u110::Lcd lcd;lcd.displayKnown=lcd.displayEnabled=true;lcd.ddramKnown.fill(true);lcd.ddram.fill(' ');
    const std::string title="P-60:Test",row="MIDI";std::copy(title.begin(),title.end(),lcd.ddram.begin());std::copy(row.begin(),row.end(),lcd.ddram.begin()+40);
    for(unsigned i=0;i<6;++i){lcd.ddram[44+i*2]=7;lcd.ddram[45+i*2]=std::uint8_t('1'+i);}return lcd;}
}
int main(){try{
    MidiActivity activity;MidiActivityDisplay display;
    check(!display.poll(activity.snapshot(),100).all,"No activity on construction");
    for(unsigned channel=0;channel<16;++channel){const std::uint8_t note[]={std::uint8_t(0x90|channel),60,100};activity.observe(note,3);}
    auto s=activity.snapshot();check(s.all==16,"All channels count even without a sounding part");
    for(auto c:s.channels)check(c==1,"Each channel has independent activity");
    auto lights=display.poll(s,1000);check(lights.all && lights.channels[1],"UI poll starts global/channel hold");
    check(display.poll(s,1119).all && !display.poll(s,1120).all,"Visible hold expires after 120 ms without new events");
    const std::uint8_t clock[]={0xf8},sysex[]={0xf0,0x41,0xf7},sense[]={0xfe},common[]={0xf1,0};
    for(const auto* data:{clock,sysex,sense,common})activity.observe(data,data==sysex?3:data==common?2:1);
    auto system=activity.snapshot();check(system.all==20 && system.channels==s.channels,"System/realtime/SysEx light global only");
    lights=display.poll(system,1300);check(lights.all && !lights.channels[0],"System message does not keep channel flash alive");
    const std::uint8_t program[]={0xc1,2},pressure[]={0xd1,2},off[]={0x81,60,0},cc[]={0xb1,7,100},bend[]={0xe1,0,64},poly[]={0xa1,60,10},zeroNote[]={0x91,60,0};
    for(const auto* data:{program,pressure,off,cc,bend,poly,zeroNote})activity.observe(data,data==program || data==pressure?2:3);
    check(activity.snapshot().channels[1]==8,"All channel message kinds including note-off and zero velocity flash channel");
    const std::uint8_t invalid[]={0x91,255,2},running[]={60,100};activity.observe(nullptr,0);activity.observe(running,2);activity.observe(invalid,3);activity.observe(program,1);
    check(activity.snapshot().channels[1]==8,"Malformed channel data cannot index or fake a channel event");
    MidiActivityDisplay opened(activity.snapshot());check(!opened.poll(activity.snapshot(),2000).all,"Opening editor does not replay old activity");
    activity.observe(clock,1);check(opened.poll(activity.snapshot(),2001).all,"New traffic after opening is visible");
    auto lcd=fixture();const auto before=lcd.stateBytes();MidiActivityDisplay::Lights overlay;overlay.channels[1]=true;
    auto row=midiActivityRow(lcd,overlay);check(row[5]=='1' && row[7]=='*' && row[9]=='3',"Channel 2 replaces its actual LCD slot only");
    lcd.ddram[45]='2';check(midiActivityRow(lcd,overlay)[5]=='*',"Duplicate receive assignments flash together");
    lcd.ddram[45]='4';check(midiActivityRow(lcd,overlay)[5]=='4',"Reassigned slot follows displayed channel rather than part index");
    overlay.channels[9]=overlay.channels[15]=true;lcd.ddram[44]=3;lcd.ddram[45]='0';lcd.ddram[46]=3;lcd.ddram[47]='6';
    row=midiActivityRow(lcd,overlay);check(row[4]==7 && row[5]=='*' && row[6]==7 && row[7]=='*',"Channels 10/16 replace the tens/separator and ones cells with bar/star");
    check(midiActivityRow(lcd,{})==lcd.row(1),"Idle restores original two-digit channel glyphs exactly");
    const auto stable=lcd.stateBytes();midiActivityRow(lcd,overlay);check(lcd.stateBytes()==stable,"Presentation overlay never mutates firmware LCD/CGRAM");
    lcd.ddram[0]='E';check(midiActivityRow(lcd,overlay)==lcd.row(1),"Edit pages remain untouched even if second row begins MIDI");
    lcd=fixture();lcd.ddram[45]='*';check(midiActivityRow(lcd,overlay)[5]=='*',"Inactive part marker is preserved");
    lcd.ddram[44]=4;lcd.ddram[45]='2';check(midiActivityRow(lcd,overlay)[5]=='2',"Unknown separator glyph does not invent a channel assignment");
    check(!before.empty(),"Synthetic fixture contains no Roland data");
    MidiActivity concurrent;std::vector<std::thread> producers;
    for(unsigned channel=0;channel<4;++channel)producers.emplace_back([&,channel]{const std::uint8_t note[]={std::uint8_t(0x90|channel),60,100};for(unsigned i=0;i<10000;++i)concurrent.observe(note,3);});
    for(auto& thread:producers)thread.join();const auto totals=concurrent.snapshot();check(totals.all==40000,"Concurrent producers do not lose global events");
    for(unsigned channel=0;channel<4;++channel)check(totals.channels[channel]==10000,"Concurrent channel counters remain isolated");
    std::cout<<"PASS: "<<checks<<" MIDI activity/overlay checks; no Roland ROMs required\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
