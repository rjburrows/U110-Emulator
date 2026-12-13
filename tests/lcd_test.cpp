#include "lcd.h"
#include "probe.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void require(bool ok,const char* why) {++checks;if (!ok) throw std::runtime_error(why);}
}
int main() {
    try {
        using L=u110::Lcd;using W=L::Write;
        L l;
        require(!l.configured && l.row(0)==std::string(16,'?') && l.knownGlyphRows()==0,"Power-up contents unknown");
        require(l.data('A',0)==W::Unconfigured && l.command(1,0)==W::Unconfigured,"No assumed configuration");
        require(l.command(0x28,0)==W::Unsupported && l.command(0x34,0)==W::Unsupported,"Unsupported four-bit/5x10 modes explicit");
        require(l.command(0x38,100)==W::Accepted && l.busyUntil==544,"8-bit configuration timing");
        const auto before=l.stateBytes();
        require(l.command(0xc,543)==W::Busy && l.data('A',543)==W::Busy && l.stateBytes()==before,"Busy writes do not mutate controller contents");
        require(l.gateStatus(543)==1 && l.gateStatus(544)==0,"Gate busy signal is bit zero and deadline inclusive");
        require(!l.takeReadyEdge(543) && l.takeReadyEdge(544) && !l.takeReadyEdge(545),"One completion edge exactly at deadline");
        require(l.command(1,544)==W::Accepted && l.busyUntil==18784,"Clear uses long busy interval");
        require(l.ddramKnown[79] && l.ddram[79]==' ' && !l.entryKnown,"Clear establishes DDRAM without assuming entry-shift state");
        require(!l.takeReadyEdge(18783) && l.takeReadyEdge(18784),"Clear completion not early");
        std::uint64_t t=18784;
        const auto command=[&](std::uint8_t v) {require(l.command(v,t)==W::Accepted,"Supported command");t=l.busyUntil;};
        const auto data=[&](std::uint8_t v) {require(l.data(v,t)==W::Accepted,"Data at ready boundary");t=l.busyUntil;};
        command(6);command(0x0f);data('A');
        require(l.row(0)=="A               " && l.cursor && l.blink,"Visible DDRAM and display flags");
        command(0xa7);data('B');require(l.address==0x40 && l.ddram[39]=='B',"Two-line address gap wraps");
        command(0xe7);data('C');require(l.address==0 && l.ddram[79]=='C',"DDRAM end wraps");
        command(4);command(0xc0);data('D');require(l.address==0x27 && l.row(1)[0]=='D',"Decrement across line boundary");
        command(0x80);data('E');require(l.address==0x67,"Reverse wraps from zero");
        command(6);command(0x80);command(0x14);require(l.address==1,"Cursor right");
        command(0x10);require(l.address==0,"Cursor left");
        command(0x18);require(l.shift==1,"Display shift left");
        command(0x1c);require(l.shift==0,"Display shift right");
        command(7);data('F');require(l.shift==1,"Entry shift follows DDRAM data");
        command(2);require(l.address==0 && l.shift==0 && l.ddram[0]=='F',"Home preserves DDRAM");
        command(0x08);require(l.row(0)==std::string(16,' '),"Display off preserves content");
        command(0x0c);require(l.row(0)[0]=='F',"Display on restores content");
        command(6);command(0x7f);data(0xff);
        require(l.cgram[63]==31 && l.address==0 && l.knownGlyphRows()==1,"CGRAM is five-bit with wrap");
        require(l.command(0x14,t)==W::Unsupported,"Unimplemented CGRAM cursor movement strict");
        command(4);command(0x40);data(0x12);require(l.address==63 && l.cgram[0]==0x12,"CGRAM reverse wrap");
        require(l.command(0,t)==W::Unsupported && l.command(0xa8,t)==W::Unsupported,"Unsupported command/address does not alias");
        command(0x30);command(6);command(0xcf);data('Z');
        require(!l.twoLines && l.address==0 && l.row(1)==std::string(16,' '),"Single-line addressing bounded to 80 cells");
        L edges;edges.command(0x38,0);edges.command(0x0c,444);edges.advanceTime(888);
        require(edges.pendingEdges==2 && edges.completedOperations==2,"Unconsumed completions retained across later operations");
        require(edges.takeReadyEdge(888) && edges.takeReadyEdge(888) && !edges.takeReadyEdge(888),"No repeated level-triggered completion");
        require(L{}.stateBytes()!=l.stateBytes() && L{}.pendingEdges==0,"Instance/reset isolation");
        // Native CPU path: LCD completes, HSI.0 vector runs an ISR, then returns.
        u110::Bytes rom(65536,0xfd);
        const u110::Bytes code={0xa1,0,0x28,0x18,0xb1,0x10,8,0xfb,0xb1,0x38,0x20,0xc7,1,0,0x11,0x20};
        const u110::Bytes handler={0xb1,0x5a,0x20,0xc7,1,0,0x21,0x20,0xf0};
        std::copy(code.begin(),code.end(),rom.begin()+0x2080);
        std::copy(handler.begin(),handler.end(),rom.begin()+0x4000);
        rom[0x2008]=0;rom[0x2009]=0x40;
        const auto original=rom;
        std::ostringstream log,negativeLog,quietLog;
        u110::ProbeOptions opts{2000,1000,1000};
        auto r=u110::probe(rom,opts,log);
        require(r.reason=="cycle_budget" && r.memory.backup[0x100]==0x5a && r.lcd.interrupts==1,"Completion reaches actual HSI.0 ISR");
        opts.lcdCompletionIrq=false;auto negative=u110::probe(rom,opts,negativeLog);
        require(negative.memory.backup[0x100]==0 && negative.lcd.interrupts==0 && negative.lcd.pendingEdges==1,"No ISR without completion edge");
        opts.lcdCompletionIrq=true;opts.traceLimit=0;auto quiet=u110::probe(rom,opts,quietLog);
        require(quiet.lcd.stateBytes()==r.lcd.stateBytes() && quiet.memory.backup==r.memory.backup && quiet.lcd.interrupts==r.lcd.interrupts && rom==original,"Logging independent; firmware unchanged");
        const auto busProbe=[](const u110::Bytes& bytes) {
            u110::Bytes image(65536,0xfd);std::copy(bytes.begin(),bytes.end(),image.begin()+0x2080);
            std::ostringstream stream;return u110::probe(image,{2000,1000,1000},stream);
        };
        auto gate=busProbe({0xb1,0x38,0x20,0xc7,1,0,0x11,0x20,
                            0xb3,1,0,0x11,0x22,0xc7,1,0,0x21,0x22,0xb3,1,2,0x11,0x22});
        require(gate.memory.backup[0x100]==1 && gate.lcd.statusReads==1,"Native CPU reads gate busy bit zero");
        require(gate.device=="memory_mapped_io" && gate.address==0x1102 && gate.operation=="read","Data readback remains strict");
        auto tooSoon=busProbe({0xb1,0x38,0x20,0xc7,1,0,0x11,0x20,0xc7,1,0,0x11,0x20});
        require(tooSoon.device=="lcd_busy_write" && tooSoon.lcd.commands==1,"Native CPU cannot bypass busy interval");
        auto unconfigured=busProbe({0xb3,1,0,0x11,0x22});
        require(unconfigured.device=="lcd_unconfigured","No invented power-up status in CPU path");
        auto alias=busProbe({0xb1,0x38,0x20,0xc7,1,1,0x11,0x20});
        require(alias.device=="memory_mapped_io" && alias.lcd.commands==0,"LCD address aliases stay unsupported");
        require(u110::jsonString(std::string(1,char(0xff)))=="\"\\u00ff\"","Extended LCD codes produce valid JSON escapes");
        std::cout << "PASS: " << checks << " LCD checks; no Roland ROMs required\n";
    } catch (const std::exception& e) {std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
