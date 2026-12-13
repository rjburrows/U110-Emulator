#include "native_engine.h"
#include "hash.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
unsigned checks=0;
void check(bool ok,const char* why) {++checks;if(!ok) throw std::runtime_error(why);}
void word(u110::Bytes& code,unsigned a,unsigned v) {
    code.insert(code.end(),{0xa1,std::uint8_t(v),std::uint8_t(v>>8),0x20,0xc3,1,std::uint8_t(a),std::uint8_t(a>>8),0x20});
}
u110::Bytes firmware(unsigned bank=0x0100,bool segments=false,unsigned selectorWord=1,bool switchToCard=false) {
    u110::Bytes code;word(code,0x143e,selectorWord);
    const unsigned parameters[]={0,bank,0x4000,0xe000,0,0,1,0};
    for (unsigned p=0;p<8;++p) {word(code,0x1400+p*4,parameters[p]);word(code,0x1400+p*4,parameters[p]);}
    word(code,0x1428,1); // read voice 1's step via the parameter readback latch
    code.insert(code.end(),{0xa3,1,4,0x14,0x22,0xc3,1,0,0x21,0x22});
    word(code,0x1422,2);
    if(segments) for(unsigned i=0;i<6;++i) word(code,0x140c,0xe000);
    if(switchToCard) word(code,0x1404,0x0900);
    code.insert(code.end(),{0x27,0xfe});
    u110::Bytes rom(65536,0xfd);rom[0x2080]=0xe7;rom[0x2081]=0x7d;rom[0x2082]=0x1f;std::copy(code.begin(),code.end(),rom.begin()+0x4000);return rom;
}
}
int main() {
    try {
        u110::Bytes waves(0x400000,0);
        // Synthetic differential loop: anchor 0, alternating +1024/-1024.
        for (unsigned a=0;a<5;++a) {
            const unsigned value=!a?0:(a&1)?0x70:0x90;
            unsigned raw=0;
            for (unsigned b=0;b<256;++b) if(u110::PcmRomRead::logicalData(std::uint8_t(b))==value) raw=b;
            waves[u110::PcmRomRead::dumpOffset(a)]=std::uint8_t(raw);
        }
        const auto rom=firmware();u110::ProbeOptions opt;opt.traceLimit=0;opt.modelPlayback=true;
        std::ostringstream oneLog,twoLog;u110::Machine one(rom,opt,oneLog,&waves),two(rom,opt,twoLog,&waves);
        float left[4800]{},right[4800]{},splitL[4800]{},splitR[4800]{};
        if(!one.render(left,right,4800,48000)) {u110::writeResult(std::cerr,one.snapshot());throw std::runtime_error("Experimental adapter runs a synthetic enabled voice");}
        for (unsigned i=0;i<4800;) {const auto n=std::min(4800-i,(i%257)+1);check(two.render(splitL+i,splitR+i,n,48000),"Variable blocks preserve the rendering clock");i+=n;}
        check(std::equal(left,left+4800,splitL) && std::equal(right,right+4800,splitR),"Whole and variably sliced rendering are sample-identical");
        check(one.snapshot().cpuRegistersSha256==two.snapshot().cpuRegistersSha256 && one.state().cycles==two.state().cycles,"Rendering block boundaries preserve CPU state and timing");
        check(one.state().memory.backup[0x100]==0 && one.state().memory.backup[0x101]==0x40,"Native word readback uses both byte lanes and the requested voice/parameter");
        float peak=0;for(float v:left) {check(std::isfinite(v),"Synthetic PCM output stays finite");peak=std::max(peak,std::abs(v));}
        check(peak>0.01f && peak<1.f && one.snapshot().playback.enabledMask==2 && one.state().playback.starts==1,"Synthetic internal-ROM voice produces bounded nonzero output");
        const auto dirtySelector=firmware(0x0100,false,0x4001);std::ostringstream dirtyLog;
        u110::Machine dirty(dirtySelector,opt,dirtyLog,&waves);
        check(dirty.render(splitL,splitR,4800,48000) && std::equal(left,left+4800,splitL) && std::equal(right,right+4800,splitR),"Native selector word ignores unrelated upper lane without changing sample parameter words or audio");
        auto legacy=opt;legacy.modelPlayback=false;std::ostringstream legacyLog;
        u110::Machine oldSelector(dirtySelector,legacy,legacyLog,&waves);
        check(!oldSelector.advanceTo(100000) && oldSelector.state().device=="pcm_selector_value" && oldSelector.state().address==0x143f,"Historical byte-bus selector profile stays strict");
        auto byteSelector=rom;const std::uint8_t explicitHigh[]={0xb1,0x40,0x20,0xc7,1,0x3f,0x14,0x20};
        std::copy(std::begin(explicitHigh),std::end(explicitHigh),byteSelector.begin()+0x4000);std::ostringstream byteLog;
        u110::Machine explicitByte(byteSelector,opt,byteLog,&waves);
        check(!explicitByte.advanceTo(100000) && explicitByte.state().device=="pcm_selector_value" && explicitByte.state().address==0x143f,"Selector word correction does not permit explicit unknown high-byte stores");
        check(one.state().playback.frames>=3399 && one.state().playback.frames<=3401,"34.816-MHz/div1024 profile clocks roughly 3400 frames in 100 ms");
        for(unsigned hostRate:{44100u,48000u,96000u}) {
            auto profile=opt;profile.playbackFrameRate=32000;std::ostringstream logA,logB;
            u110::Machine rateA(rom,profile,logA,&waves),rateB(rom,profile,logB,&waves);
            const auto count=hostRate/10;std::vector<float> al(count),ar(count),bl(count),br(count);
            check(rateA.render(al.data(),ar.data(),count,hostRate),"Explicit 32kHz candidate renders at supported host rates");
            for(unsigned i=0;i<count;) {const auto n=std::min(count-i,(i%137)+1);check(rateB.render(bl.data()+i,br.data()+i,n,hostRate),"32kHz rendering carries time across irregular blocks");i+=n;}
            check(al==bl && ar==br,"32kHz native output is independent of host block boundaries");
            check(rateA.state().playback.frames>=3199 && rateA.state().playback.frames<=3201,"32kHz uses the exact 375 CPU tick frame period");
            std::ostringstream stateA,stateB;u110::writeResult(stateA,rateA.snapshot());u110::writeResult(stateB,rateB.snapshot());
            check(stateA.str()==stateB.str() && stateA.str().find("\"frame_rate_hz\":32000")!=std::string::npos,"Candidate profile is identified and preserves complete sliced CPU/device state");
        }
        {auto unsupported=opt;unsupported.playbackFrameRate=33000;bool refused=false;std::ostringstream log;
            try {u110::Machine invalid(rom,unsupported,log,&waves);}catch(const std::runtime_error&){refused=true;}
            check(refused,"Unvalidated playback frame profiles are refused");}
        {std::ostringstream boundedLog;u110::Machine bounded(rom,opt,boundedLog,&waves);
            check(bounded.renderBounded(splitL,splitR,4800,48000,512),"Bounded renderer accepts the supported per-sample instruction budget");
            check(std::equal(left,left+4800,splitL),"Healthy bounded rendering matches the unrestricted diagnostic samples");
            std::ostringstream limitedLog;u110::Machine limited(rom,opt,limitedLog,&waves);
            check(!limited.renderBounded(splitL,splitR,4800,48000,1) && limited.state().reason=="instruction_budget","Insufficient CPU budget terminates rather than running indefinitely");}
        const auto envelope=one.voiceEnvelope(1);
        check(envelope && envelope->enabled && envelope->rate==0 && envelope->targetCode==0xe0 && envelope->volume==envelope->target && envelope->increment==0,"Diagnostic envelope view matches held runtime parameter RAM");
        check(!one.voiceEnvelope(32),"Invalid diagnostic voice has no state");
        const auto segmentRom=firmware(0x0100,true);
        std::ostringstream plainLog,semanticLog;u110::Machine plain(segmentRom,opt,plainLog,&waves);
        opt.playbackTraceLimit=3;u110::Machine semantic(segmentRom,opt,semanticLog,&waves);
        check(plain.render(left,right,4800,48000) && semantic.render(splitL,splitR,4800,48000),"Diagnostic fixture renders with and without semantic tracing");
        check(std::equal(left,left+4800,splitL),"Envelope diagnostics leave rendered samples unchanged");
        std::ostringstream plainState,semanticState;u110::writeResult(plainState,plain.snapshot());u110::writeResult(semanticState,semantic.snapshot());
        check(plainState.str()==semanticState.str(),"Semantic diagnostics leave complete CPU/device/counter snapshots unchanged");
        unsigned events=0;std::string line;std::istringstream rows(semanticLog.str());
        while(std::getline(rows,line)) if(line.find("\"type\":\"pcm_envelope\"")!=std::string::npos) ++events;
        check(events==3 && semanticLog.str().find("\"event\":\"segment\"")!=std::string::npos,"Separate semantic trace budget bounds enabled segment events");
        check(plainLog.str().find("pcm_envelope")==std::string::npos,"Default trace has no semantic additions");
        opt.playbackTraceLimit=0;opt.registerTracePcs={0x4000,0x4009,0x4012};opt.registerTraceWords={0x20};opt.registerTraceLimit=2;
        std::ostringstream registerLog;u110::Machine registers(segmentRom,opt,registerLog,&waves);
        check(registers.render(splitL,splitR,4800,48000) && std::equal(left,left+4800,splitL),"Register taps leave rendered samples unchanged");
        std::ostringstream registerState;u110::writeResult(registerState,registers.snapshot());
        check(registerState.str()==plainState.str(),"Instruction-entry taps leave complete CPU/device state unchanged");
        rows.clear();rows.str(registerLog.str());events=0;
        while(std::getline(rows,line)) if(line.find("\"type\":\"cpu_registers\"")!=std::string::npos) ++events;
        check(events==2 && registerLog.str().find("\"32\":1")!=std::string::npos,"Register tracing is bounded and observes entry values after the preceding instruction");
        for(const auto words:std::vector<std::vector<std::uint8_t>>{{0x16},{0x21},{0x20,0x20}}) {
            opt.registerTraceWords=words;bool refused=false;
            try {u110::Machine invalid(segmentRom,opt,registerLog,&waves);}catch(const std::runtime_error&){refused=true;}
            check(refused,"Register taps refuse SFR, unaligned and duplicate word requests");
        }
        opt.registerTraceWords.clear();opt.registerTracePcs.clear();opt.registerTraceLimit=0;
        std::ostringstream strictLog;opt.modelPlayback=false;auto strict=u110::probe(rom,opt,strictLog,&waves);
        check(strict.reason=="unmodeled_device" && strict.device=="pcm_unmapped_register","Default diagnostic refuses experimental readback commands");
        u110::Machine noPlayback(rom,opt,strictLog,&waves);check(!noPlayback.voiceEnvelope(0),"Conservative machine exposes no invented runtime envelope");
        opt.modelPlayback=true;const auto cardRom=firmware(0x0900);std::ostringstream cardLog;u110::Machine card(cardRom,opt,cardLog,&waves);
        check(!card.advanceTo(1200000) && card.state().device=="pcm_playback_context","Absent card wave windows are refused on voice activation");
        // Mount separate copies of the same synthetic dump in two sockets on
        // different machines. The physical slot-to-bank permutation still applies.
        auto base=std::make_shared<u110::NativeRoms>();
        base->waves=std::make_shared<const u110::Bytes>(0x400000,0);
        base->decodedWaves=base->waves;
        const auto cardImage=std::make_shared<const u110::Bytes>(waves.begin(),waves.begin()+0x80000);
        u110::PcmCardImages firstImages{},secondImages{};
        firstImages[0]=cardImage;
        secondImages[1]=std::make_shared<const u110::Bytes>(*cardImage);
        u110::PcmCardSlots firstSlots{},secondSlots{};
        firstSlots[0].sha256=secondSlots[1].sha256=u110::sha256(*cardImage);
        auto first=u110::withPcmCards(base,firstImages,firstSlots);
        const auto second=u110::withPcmCards(base,secondImages,secondSlots);
        check(first->cardWaveBanks==1 && second->cardWaveBanks==4 &&
              first->waves==base->waves && second->decodedWaves==base->decodedWaves,
              "Each slot selects its hardware bank while retaining the shared internal maps");
        check(first->cardWaves[0] && first->cardWaves[0]==second->cardWaves[2] &&
              firstImages[0]==secondImages[1] && firstImages[0]==first->cardWaves[0]->raw,
              "Different layouts share identical raw and decoded card storage");
        auto firstOptions=opt;
        firstOptions.cardWaveBanks=first->cardWaveBanks;
        auto secondOptions=opt;
        secondOptions.cardWaveBanks=second->cardWaveBanks;
        const auto secondRom=firmware(0x2900);
        std::ostringstream firstCardLog,secondCardLog;
        u110::Machine firstCard(cardRom,firstOptions,firstCardLog,first->waves.get(),nullptr,
                                first->decodedWaves.get(),&first->cardWaves);
        u110::Machine secondCard(secondRom,secondOptions,secondCardLog,second->waves.get(),nullptr,
                                 second->decodedWaves.get(),&second->cardWaves);
        check(firstCard.render(left,right,4800,48000) && secondCard.render(splitL,splitR,4800,48000) &&
              std::equal(left,left+4800,splitL) &&
              std::any_of(left,left+4800,[](float sample){return std::abs(sample)>.01f;}),
              "Both hardware slots play the same nonzero samples from the shared bank");
        firstImages[0].reset();
        auto removed=u110::withPcmCards(base,firstImages,{});
        check(removed==base,"An empty card layout reuses the complete base ROM set");
        firstCard.changeCardWaves(*removed->waves,*removed->decodedWaves,0,1);
        first.reset();
        check(firstCard.render(left,right,4800,48000) && secondCard.render(splitL,splitR,4800,48000) &&
              firstCard.state().cardSense.presentSlots==0 && secondCard.state().cardSense.presentSlots==2 &&
              std::all_of(left+4,left+4800,[](float sample){return sample==0;}) &&
              std::any_of(splitL,splitL+4800,[](float sample){return std::abs(sample)>.01f;}),
              "Removing one card silences only its machine and leaves the other instance audible");
        const auto switchedRom=firmware(0x0100,false,1,true);
        std::ostringstream switchedLog;
        u110::Machine switched(switchedRom,opt,switchedLog,&waves);
        check(!switched.advanceTo(1200000) && switched.state().device=="pcm_card_playback"
              && switched.state().playback.starts==1,
              "A running internal voice still faults if firmware writes a card bank");
        std::cout << "PASS: " << checks << " experimental PCM adapter checks; synthetic data only; no U-110 release-envelope acceptance\n";
    }catch(const std::exception& e){std::cerr << "FAIL: " << e.what() << '\n';return 1;}
}
