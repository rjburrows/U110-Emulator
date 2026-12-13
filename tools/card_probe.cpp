#include "part_editing_audit.h"
#include "rom_catalog.h"
#include "pcm_cards.h"
#include <iostream>

namespace {
using namespace u110;
using u110::acceptance::PartAudit;
using u110::acceptance::require;

struct Card {
    RomSpec rom;
    unsigned number;
    const char* firstTone;
    Bytes bytes;
};

void mount(NativeRoms& roms,Bytes& map,const Card& card,unsigned slot) {
    const auto bank=CardSense::waveBankForSlot(slot);
    mountPcmCard(map,card.bytes,slot);
    roms.cardWaveBanks|=1u<<bank;
}

void selectTone(PartAudit& audit,const Card& card) {
    audit.enterPart(0);
    audit.adjust(card.number);
    audit.tap(3); // Move from Tone Media to Tone Number.
    audit.tap(4); // Factory patch 1 starts at tone number 2.
    audit.row(card.firstTone);
    audit.play();
}

float audition(PartAudit& audit,unsigned slot) {
    audit.midi(0x90,60,100);
    const auto peak=audit.render(180);
    const auto frame=audit.engine.snapshot();
    require(peak>.001f && frame.playback.enabledMask,"Card tone must sound");
    const auto expectedBank=(CardSense::waveBankForSlot(slot)*0x10)|8;
    for(unsigned voice=0;voice<32;++voice) {
        if(!(frame.playback.enabledMask&(std::uint32_t{1}<<voice)))continue;
        require((frame.pcm.parameters[voice][3]&0x38)==expectedBank,
                "Active voice must read samples from the chosen card socket");
    }
    audit.midi(0x80,60,0);
    audit.release();
    require(audit.render(50)==0,"Card voice must reach silence after note-off");
    return peak;
}
}

int main(int argc,char** argv) {try {
    if(argc!=4)throw std::runtime_error("Usage: u110_card_probe ROM_FOLDER CARD_08_FILE CARD_09_FILE");
    Card cards[]={
        {{"SN-U110-08","sn-u110-08.bin",0x80000,"fe8eb62e08e70048a0a8b225eb765df3a8afef4f5bbf1fac3e1eaa997aa33a53"},8,"FANTASIA",{}},
        {{"SN-U110-09","sn-u110-09.bin",0x80000,"c964b871570ea2792154c4e3aa52b390cf7a0d580aa8c7bc206e8a7ca21e1602"},9,"BRIGHT EP1",{}}
    };
    for(unsigned i=0;i<2;++i) {
        cards[i].bytes=readBounded(argv[i+2],cards[i].rom.size);
        validateRom(cards[i].rom,cards[i].bytes);
    }

    auto images=loadRoms(argv[1],catalog());
    std::vector<Bytes> waves;
    for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));
    const auto internal=assembleWaves(waves);
    const auto configured=[&](const Card& first,unsigned firstSlot,const Card* second=nullptr,unsigned secondSlot=0){
        auto roms=std::make_shared<NativeRoms>();
        roms->firmware=std::make_shared<const u110::Bytes>(images[0].bytes);
        auto map=internal;
        mount(*roms,map,first,firstSlot);
        if(second)mount(*roms,map,*second,secondSlot);
        roms->waves=std::make_shared<const Bytes>(std::move(map));
        return roms;
    };
    for(const auto& card:cards)for(unsigned slot=0;slot<4;++slot) {
        PartAudit audit(configured(card,slot));
        require(audit.engine.snapshot().cardSense.presentSlots==(1u<<slot),"Wrong socket sense state");
        selectTone(audit,card);
        const auto peak=audition(audit,slot);
        std::cout<<card.rom.id<<" in socket "<<slot+1<<" | "<<card.firstTone<<" | peak "<<peak<<std::endl;
    }

    const auto pair=configured(cards[0],1,&cards[1],2);
    for(unsigned i=0;i<2;++i) {
        PartAudit audit(pair);
        selectTone(audit,cards[i]);
        audition(audit,i+1);
        std::cout<<cards[i].rom.id<<" | selected with both cards mounted"<<std::endl;
        audit.writeCurrent();
        const auto memory=audit.engine.batteryImage();
        PartAudit recalled(pair,&memory);
        recalled.select(1);
        recalled.select(0);
        audition(recalled,i+1);
        std::cout<<cards[i].rom.id<<" | patch write and cold recall passed"<<std::endl;
    }
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
