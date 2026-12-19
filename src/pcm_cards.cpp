#include "pcm_cards.h"
#include "card_sense.h"
#include "hash.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace u110 {
namespace {
struct CardIdentity {
    unsigned id;
    const char* name;
    std::uint32_t crc;
    const char* sha256=nullptr;
};
// External raw card identities from MAME's hash/u110_card.xml.
constexpr CardIdentity catalogue[]={
    {1, "Pipe Organs and Harpsichords",0x8a99cfce},
    {2, "Latin and FX Percussion",0x7f347263},
    {3, "Ethnic",0x7f14c801},
    {4, "Electric Grand Pianos and Clavi",0x39e0e70b},
    {5, "Orchestra Strings",0x844b2456},
    {6, "Orchestra Winds",0xc715c9aa},
    {7, "Electric Guitars",0x6fb3a4f4},
    {8, "Synthesizer",0x104f3974,"fe8eb62e08e70048a0a8b225eb765df3a8afef4f5bbf1fac3e1eaa997aa33a53"},
    {9, "Guitar & Keyboards",0xaf1c2778,"c964b871570ea2792154c4e3aa52b390cf7a0d580aa8c7bc206e8a7ca21e1602"},
    {10, "Rock Drums",0xc219c27e},
    {11, "Sound Effects",0x0ee5274d},
    {12, "Sax & Trombone",0x39c78747},
    {13, "Super Strings",0x4cbf140a},
    {14, "Super Acoustic Guitar",0xcf5e6371},
    {15, "Super Brass",0x2df93109},
    {spla01, "Sound Elements Vol. 1", 0xe51284a1, "dbaa4cdaabf9d96a263a8e0893ff01ba5da64af9a0b9b642e391112aebfcd2fd"},
    {25, "Akkordeon", 0x12a18917, "32b55136e9f89c1a9d16ee34ef97d289f5f8de8d58def1320c8039da7df52dbc"},
    {30, "Orchestral", 0x57c740c9, "5dc681376e1e3054e142e233234e81fdd38b87aca8e88b4d2c879add490d6688"},
    {31, "Rhythm Section", 0x90ea2ea8, "43cbbad92355b6e4f790ad8bbcf56f5f28ed8b9d0bc875cd82a943887455ea8a"}
};
constexpr std::size_t cardSize=0x80000;

constexpr std::size_t accordionSize = 128 * 1024;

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
    for (const auto& card : catalogue)
        if (card.id == number) return card.name;
    return {};
}

// A8..A15 select 256-byte pages inside each 64 KiB bank. Reversal is its own inverse.
static void reversePageAddress(Bytes& bytes) {
    if (bytes.size() != cardSize && bytes.size() != accordionSize) throw std::runtime_error("Expected a 512 KiB card image");
    for (unsigned page = 0; page < 256; ++page) {
        unsigned other = 0;
        for (unsigned bit = 0; bit < 8; ++bit) other = (other << 1) | ((page >> bit) & 1);
        if (page >= other) continue;
        for (std::size_t bank = 0; bank < bytes.size(); bank += 65536) {
            auto* base = bytes.data() + bank;
            std::swap_ranges(base + page * 256, base + (page + 1) * 256, base + other * 256);
        }
    }
}

bool validPcmCardPath(const std::string& path) {
    if(path.empty() || path.size()>4096 || path.find('\0')!=std::string::npos)return false;
    const std::filesystem::path file(path);
    auto extension=file.extension().string();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
    return file.is_absolute() && (extension==".bin" || extension==".rom");
}

Bytes readPcmCard(PcmCardSlot& slot) {
    if (!validPcmCardPath(slot.path)) throw std::runtime_error("Choose a .bin or .rom card file.");
    const auto path = std::filesystem::u8path(slot.path);
    auto bytes = readBounded(path, cardSize);
    if (bytes.size() != cardSize && bytes.size() != accordionSize)
        throw std::runtime_error("Expected a 512 KiB card image or 128 KiB Musitronics Akkordeon.");

    // Always validate, fingerprint and decode the same canonical representation.
    const auto identify = [&]() {
        const auto crc = crc32(bytes);
        return std::find_if(std::begin(catalogue), std::end(catalogue),
                            [crc](const auto& identity) { return identity.crc == crc; });
    };
    auto card = identify();
    const bool reversed = card == std::end(catalogue);
    if (reversed) {
        reversePageAddress(bytes);
        card = identify();
    }
    if (card == std::end(catalogue)) throw std::runtime_error("Unrecognized PCM card image.");
    auto digest = u110::sha256(bytes);
    const unsigned number = card->id;
    if ((number == 25) != (bytes.size() == accordionSize))
        throw std::runtime_error("Wrong size for this PCM card.");
    if ((card->sha256 && digest != card->sha256) ||
        (!slot.sha256.empty() && (slot.number != number || slot.sha256 != digest)))
        throw std::runtime_error("PCM card image does not match the saved card.");
    // Mirror the validated 128 KiB dump across the socket's 512 KiB address space.
    if (number == 25) {
        bytes.resize(cardSize);
        for (std::size_t i = accordionSize; i < bytes.size(); i += accordionSize)
            std::copy_n(bytes.begin(), accordionSize, bytes.begin() + i);
    }
    slot.sha256 = std::move(digest);
    slot.number = number;
    slot.mounted = true;
    slot.reversedPages = reversed;
    return bytes;
}

void mountPcmCard(Bytes& map,const Bytes& card,unsigned slot) {
    if(map.size()!=0x400000 || card.size()!=cardSize || slot>=4)
        throw std::invalid_argument("Invalid PCM card wave window.");
    const auto bank=CardSense::waveBankForSlot(slot);
    std::copy(card.begin(),card.end(),map.begin()+bank*0x100000+cardSize);
}
}
