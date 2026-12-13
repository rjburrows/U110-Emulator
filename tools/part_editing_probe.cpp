#include "part_editing_audit.h"
#include "rom_catalog.h"
#include <iostream>
int main(int argc,char** argv){try{
    if(argc!=2)throw std::runtime_error("Usage: u110_part_editing_probe ROM_FOLDER");
    auto images=u110::loadRoms(argv[1],u110::catalog());auto roms=std::make_shared<u110::NativeRoms>();roms->firmware=std::make_shared<const u110::Bytes>(std::move(images[0].bytes));
    std::vector<u110::Bytes> waves;for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));roms->waves=std::make_shared<const u110::Bytes>(u110::assembleWaves(waves));
    u110::acceptance::runPartEditingAudit(roms,std::cout);
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
