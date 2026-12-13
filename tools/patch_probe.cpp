#include "native_engine.h"
#include "rom_catalog.h"
#include <iostream>
int main(int argc,char**argv){try {
    if(argc!=2)throw std::runtime_error("Usage: u110_patch_probe ROM_FOLDER");
    auto im=u110::loadRoms(argv[1],u110::catalog());auto r=std::make_shared<u110::NativeRoms>();r->firmware=std::make_shared<const u110::Bytes>(std::move(im[0].bytes));std::vector<u110::Bytes>w;for(unsigned i=1;i<5;++i)w.push_back(std::move(im[i].bytes));r->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(w));u110::NativeEngine e(r);
    float left[256],right[256];const auto render=[&](unsigned n){float peak=0;while(n){auto count=std::min(n,256u);e.render(left,right,count,48000,.75f);n-=count;for(unsigned i=0;i<count;++i)peak=std::max(peak,std::abs(left[i]));}if(e.fault())throw std::runtime_error(e.snapshot().device);return peak;};
    for(unsigned p=0;p<64;++p){const std::uint8_t pc[]={0xcf,std::uint8_t(p)};e.midi(pc,2);render(9600);const auto f=e.panelFrame();
        const auto key=std::uint8_t(p>=48 && p<=50?36:60);const std::uint8_t on[]={0x90,key,100},off[]={0x80,key,0};e.midi(on,3);auto peak=render(12000);e.midi(off,3);unsigned release=0;
        do{render(4800);release+=100;}while(e.snapshot().playback.enabledMask && release<60000);
        const auto mask=e.snapshot().playback.enabledMask;
        std::cout<<"{\"program\":"<<p<<",\"row0\":"<<u110::jsonString(f.lcd.row(0))<<",\"row1\":"<<u110::jsonString(f.lcd.row(1))<<",\"key\":"<<unsigned(key)<<",\"peak\":"<<peak<<",\"release_ms\":"<<release<<",\"mask_after_release\":"<<mask<<"}\n";
        if(peak<0.0001f || mask)throw std::runtime_error("Factory patch audio/release acceptance failed");
    }
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
