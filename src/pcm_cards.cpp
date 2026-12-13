#include "pcm_cards.h"
#include "card_sense.h"
#include "hash.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace u110 {
namespace {
struct CardIdentity {
    const char* name;
    std::uint32_t crc;
    const char* sha256=nullptr;
};
// External raw card identities from MAME's hash/u110_card.xml.
constexpr CardIdentity catalogue[]={
    {"Pipe Organs and Harpsichords",0x8a99cfce},
    {"Latin and FX Percussion",0x7f347263},
    {"Ethnic",0x7f14c801},
    {"Electric Grand Pianos and Clavi",0x39e0e70b},
    {"Orchestra Strings",0x844b2456},
    {"Orchestra Winds",0xc715c9aa},
    {"Electric Guitars",0x6fb3a4f4},
    {"Synthesizer",0x104f3974,"fe8eb62e08e70048a0a8b225eb765df3a8afef4f5bbf1fac3e1eaa997aa33a53"},
    {"Guitar & Keyboards",0xaf1c2778,"c964b871570ea2792154c4e3aa52b390cf7a0d580aa8c7bc206e8a7ca21e1602"},
    {"Rock Drums",0xc219c27e},
    {"Sound Effects",0x0ee5274d},
    {"Sax & Trombone",0x39c78747},
    {"Super Strings",0x4cbf140a},
    {"Super Acoustic Guitar",0xcf5e6371},
    {"Super Brass",0x2df93109}
};
constexpr std::size_t cardSize=0x80000;

std::uint32_t crc32(const Bytes& bytes) {
    std::uint32_t crc=0xffffffff;
    for(const auto byte:bytes) {
        crc^=byte;
        for(unsigned bit=0;bit<8;++bit)
            crc=(crc>>1)^((0u-(crc&1))&0xedb88320);
    }
    return ~crc;
}
}

std::string_view pcmCardLibrary(unsigned number) {
    if(number<1 || number>std::size(catalogue))return {};
    return catalogue[number-1].name;
}

bool validPcmCardPath(const std::string& path) {
    if(path.empty() || path.size()>4096 || path.find('\0')!=std::string::npos)return false;
    const std::filesystem::path file(path);
    auto extension=file.extension().string();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
    return file.is_absolute() && (extension==".bin" || extension==".rom");
}

Bytes readPcmCard(PcmCardSlot& slot) {
    if(!validPcmCardPath(slot.path))throw std::runtime_error("Choose an absolute .bin or .rom file path.");
    auto bytes=readBounded(slot.path,cardSize);
    if(bytes.size()!=cardSize)throw std::runtime_error("SN-U110 card images must contain exactly 512 KiB.");
    const auto crc=crc32(bytes);
    const auto* card=std::find_if(std::begin(catalogue),std::end(catalogue),[crc](const auto& identity){return identity.crc==crc;});
    if(card==std::end(catalogue))throw std::runtime_error("Unrecognized SN-U110 card image.");
    auto digest=sha256(bytes);
    const unsigned number=unsigned(card-catalogue)+1;
    if((card->sha256 && digest!=card->sha256) ||
       (!slot.sha256.empty() && (slot.number!=number || slot.sha256!=digest)))
        throw std::runtime_error("PCM card image does not match the saved card.");
    slot.sha256=std::move(digest);
    slot.number=number;
    slot.mounted=true;
    return bytes;
}

void mountPcmCard(Bytes& map,const Bytes& card,unsigned slot) {
    if(map.size()!=0x400000 || card.size()!=cardSize || slot>=4)
        throw std::invalid_argument("Invalid PCM card wave window.");
    const auto bank=CardSense::waveBankForSlot(slot);
    std::copy(card.begin(),card.end(),map.begin()+bank*0x100000+cardSize);
}
}
