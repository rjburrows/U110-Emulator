#include "../tools/part_editing_audit.h"
#include "rom_catalog.h"
#include "pcm_cards.h"
#include "../plugin/PatchMedia.h"
#include <iostream>

using namespace u110;
using u110::acceptance::PartAudit;

static void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

static std::string digits(unsigned n) { return std::to_string(100 + n).substr(1); }

static std::string stem(unsigned id) {
    if (id == spla01) return "sn-spla-01";
    if (id == 25) return "musitronics_akkordeon";
    if (id == 30) return "sn-mv30-02";
    if (id == 31) return "sn-mv30-01";
    return "sn-u110-" + digits(id);
}

static u110::Bytes load(const std::filesystem::path& dir, unsigned n, PcmCardSlot& slot) {
    slot.path = (dir / (stem(n) + ".bin")).u8string();
    auto bytes = readPcmCard(slot);
    check(slot.mounted && slot.number == n, "Card identification");
    PcmCardSlot saved;
    saved.path = slot.path;
    saved.number = n;
    saved.sha256 = slot.sha256;
    check(readPcmCard(saved) == bytes && saved.reversedPages == slot.reversedPages, "Restore card");
    saved.path = (dir / (stem(n) + ".rom")).u8string();
    check(readPcmCard(saved) == bytes && saved.reversedPages != slot.reversedPages,
          "Both layouts must yield identical card data and fingerprint");
    check(!validPcmCardPath(saved.path + ".zip"), "Archives must be extracted first");
    saved.sha256.assign(64, '0');
    try { readPcmCard(saved); } catch (const std::runtime_error&) { return bytes; }
    throw std::runtime_error("Accepted changed card");
}

float audition(PartAudit& audit,unsigned slot, unsigned key) {
    audit.midi(0x90,key,100);
    const auto peak=audit.render(50);
    const auto frame=audit.engine.snapshot();
    check(peak>.001f && frame.playback.enabledMask,"Card tone must sound");
    const auto expectedBank=(CardSense::waveBankForSlot(slot)*0x10)|8;
    for(unsigned voice=0;voice<32;++voice) {
        if(!(frame.playback.enabledMask&(std::uint32_t{1}<<voice)))continue;
        check((frame.pcm.parameters[voice][3]&0x38)==expectedBank,
                "Active voice must read samples from the chosen card socket");
    }
    audit.midi(0x80,key,0);
    audit.release();
    check(audit.render(50)==0,"Card voice must reach silence after note-off");
    return peak;
}
int main(int argc, char** argv) try {
    check(argc == 3, "Expected ROM and card directories");
    auto images=loadRoms(argv[1],catalog());
    std::vector<Bytes> waves;
    for(unsigned i=1;i<5;++i)waves.push_back(std::move(images[i].bytes));
    const auto internal=assembleWaves(waves);
    auto base = std::make_shared<NativeRoms>();
    base->firmware = std::make_shared<const Bytes>(images[0].bytes);
    base->waves = std::make_shared<const Bytes>(internal);
    for (unsigned n : {101u, 25u, 30u, 31u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u}) {
        unsigned slot = n % 4, other = (n + 1) % 4;
        PcmCardImages cards{};
        PcmCardSlots slots{};
        cards[slot] = std::make_shared<const Bytes>(load(argv[2], n, slots[slot]));
        cards[other] = std::make_shared<const Bytes>(load(argv[2], n > 15 ? 2 : n % 15 + 1, slots[other]));
        auto pair = withPcmCards(base, cards, slots);
        PartAudit audit(pair);
        audit.enterPart(0);
        audit.adjust(toneMedia(n));
        audit.tap(3);
        audit.tap(4);
        std::cout << digits(n) << " " << audit.engine.panelFrame().lcd.row(1) << std::flush;
        audit.play();
        const unsigned key = n == 31 || n == 10 || n == 2 ? 36 : 60;
        std::cout << " peak " << audition(audit, slot, key) << std::endl;
        audit.writeCurrent();
        auto memory = audit.engine.batteryImage();
        check(!missingMedia(memory, slots)[toneMedia(n)][0], "Mounted card should satisfy patch 1");
        check(missingMedia(memory, {})[toneMedia(n)][0], "Stored patch should report missing card");
        PartAudit recalled(pair, &memory);
        recalled.select(1);
        recalled.select(0);
        audition(recalled, slot, key);
        std::shared_ptr<const NativeRoms> empty = base;
        recalled.engine.changeCardRoms(empty);
        recalled.render(500);
        check(!recalled.engine.snapshot().cardSense.presentSlots, "Card removal");
    }
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
